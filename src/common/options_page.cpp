// Recomp Settings, Mouse and Keyboard and Extended Controls on a page of the game's own menus, with its rows, values
// and input replaced. Achievements, single player's, are a category of Recomp Settings.
#include "common/options_page.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <iterator>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "app/app.h"
#include "common/achievement_popup.h"
#include "common/achievement_sync.h"
#include "common/dialog.h"
#include "common/guest_float.h"
#include "common/image.h"
#include "common/keys.h"
#include "common/language.h"
#include "common/menu_mouse.h"
#include "common/menu_parts.h"
#include "common/mouse.h"
#include "common/options_menu.h"
#include "common/panel_rows.h"
#include "common/translations.h"
#include "common/widescreen.h"
#include "common/win32.h"
#include "cpu/dispatch.h"
#include "xam/xam.h"

using kernel::CallGuest;
using kernel::R32;
using kernel::R8;
using kernel::W32;

namespace {

namespace O = cod3::options;
using cod3::ByImage;
using cod3::CallSlot;
using cod3::FindPanelPicture;
using cod3::FindPanelText;
using cod3::GameWords;
using cod3::GuestText;
using cod3::kPageNames;
using cod3::OnPanel;
using cod3::PageLayout;
using cod3::RowAt;
using cod3::RowCount;
using cod3::Selected;
using cod3::StoreFloat;
using cod3::TextY;

// a menu
constexpr uint32_t kStyle = 0x33;  // a byte
constexpr uint32_t kAddRow = 0x10;  // vtable slots, (index, text, delete the text with the row)
constexpr uint32_t kPlaySound = 0x1C;
constexpr uint32_t kSelect = ByImage(0xA4, 0xC0);  // (row, 1)

constexpr uint32_t kControlsMenu = ByImage(0x82072094, 0);  // single player's, vtable
constexpr int kLayoutRows = 2;  // stick and button layout, the game's rows that open a page
// FEMENU_OP_HELPBAR and FEMENU_HELPBAR_LRSELECT, multiplayer's options have the same for both
constexpr uint32_t kSelectHelp = ByImage(0x8206FC3C, 0x8206D92C);
constexpr uint32_t kChangeHelp = ByImage(0x8206FFE4, 0x8206D92C);

// a row
constexpr uint32_t kRowText = 0x10;
constexpr uint32_t kSetDisabled = ByImage(0x20, 0x40);
constexpr uint32_t kSetRowText = 0x30;

// texts and pictures, vtable slots
constexpr uint32_t kShown = 0x38;
constexpr uint32_t kShow = 0x3C;
constexpr uint32_t kSetText = 0x84;  // (name, or the text itself), copied
constexpr uint32_t kSetAlpha = 0x88;
constexpr uint32_t kSetTextY = 0x9C;
constexpr uint32_t kTextWidth = 0xF0;
constexpr uint32_t kAlign = ByImage(0x124, 0x134);  // (x, y): from where a text is placed to its corner, f1 x scale
constexpr uint32_t kSetPictureAt = 0x9C;  // (x, y)
constexpr uint32_t kPictureX = 0xAC;
constexpr uint32_t kCloneText = ByImage(0x120, 0x130);
constexpr uint32_t kSetMostLines = ByImage(0x164, 0x17C);  // of a text of several lines, which cuts those past them

// a text
constexpr uint32_t kTextX = 0x2C;
constexpr uint32_t kTextScaleX = 0x38;

// a text of several lines
constexpr uint32_t kTextLineHeight = 0x7C;
constexpr uint32_t kLineCount = 0x88;
constexpr uint32_t kLines = 0x90;
constexpr uint32_t kLineBytes = 0x20;
constexpr uint32_t kLineY = 0x08;
constexpr uint32_t kHelpLines = 2;  // the longest achievement description's, wrapped

// Game_StartSound (handle out, entity, name, 0, multiplayer 1, 0, place, velocity, four floats)
constexpr uint32_t kSoundEntity = ByImage(0x82A2A2C4, 0x82BCBF80);
constexpr uint32_t kSoundDefault = ByImage(0x825D121C, 0x825DA49C);  // each of the floats
constexpr uint32_t kNowhere = ByImage(0x82065610, 0x820641C0);       // a zero vector
constexpr uint32_t kChangeSound = ByImage(0x8206FAA0, 0x8206E370);   // the one the game plays as a menu opens

// rows of a list that are no category
constexpr O::Row kReset{O::Row::Heading, -3, "RESET TO DEFAULT"};
constexpr O::Row kAchievements{O::Row::Heading, -4, "ACHIEVEMENTS"};
// and of the achievements' list, whose others are the achievements by id past kFirstAchievement
constexpr O::Row kAchievementCount{O::Row::Heading, -5, "SINGLE PLAYER"};
constexpr O::Row kResetAchievements{O::Row::Heading, -6, "RESET ACHIEVEMENTS"};
constexpr int kFirstAchievement = 1000;
constexpr uint16_t kMultiplayerIds[] = {53, 54, 55, 56, 60, 63, 66, 68, 72};  // ranked matches, left off

uint32_t g_taken = 0;  // the page showing it
const PageLayout* g_layout = nullptr;
uint32_t g_values = 0;  // the recomp's value texts, in place of the page's own
uint32_t g_page_values = 0;
double g_value_drop = 0;  // how far below its label a value is
// a picture hidden while it shows the recomp's
struct Hidden {
    uint32_t picture;
    bool shown;  // before
};
std::vector<Hidden> g_hidden;
// a vertex colour faded out, so no line or band shows below the rows
struct Faded {
    uint32_t at;
    uint32_t colour;  // before
};
std::vector<Faded> g_faded;
O::Page g_page = O::Page::Settings;
int g_category = -1;  // in the page's list, below 0 while that list is shown
std::vector<O::Row> g_rows;  // shown now
int g_first = 0;  // the one the first line shows
std::vector<xam::Achievement> g_achievements;
std::vector<std::string> g_achievement_names;  // the rows' labels, in capitals

// a bind waits until the key that started it is up, then for its key, then until that one is up
enum class Capture { Idle, Starting, Waiting, Ending };
Capture g_capture = Capture::Idle;

void SetText(PPCContext& ctx, uint32_t text, std::string_view characters) {
    CallSlot(ctx, text, kSetText, GuestText(characters));
}

// between the page's own lists, where no menu opens
void PlayChangeSound(PPCContext& ctx) {
    static const uint32_t handle = mem::AllocSystem(4);
    for (int i = 1; i <= 4; i++) ctx.f[i] = GF(kSoundDefault);
    uint32_t entity = R32(kSoundEntity);
    CallGuest(ctx, SYM(Game_StartSound), {handle, entity, kChangeSound, 0, cod3::kMultiplayer, 0, kNowhere, kNowhere});
}

std::vector<O::Row> Categories() {
    std::vector<O::Row> out;
    for (const O::Row& r : O::Rows(g_page))
        if (r.kind == O::Row::Heading) out.push_back(r);
    if (!cod3::kMultiplayer && g_page == O::Page::Settings) out.push_back(kAchievements);
    out.push_back(kReset);
    return out;
}

bool IsAchievement(const O::Row& row) { return row.id >= kFirstAchievement; }

const xam::Achievement* AchievementOf(const O::Row& row) {
    if (!IsAchievement(row)) return nullptr;
    for (const xam::Achievement& a : g_achievements) {
        if (a.id == row.id - kFirstAchievement) return &a;
    }
    return nullptr;
}

// the count, the earned ones first, then the reset
std::vector<O::Row> AchievementRows() {
    g_achievements = cod3::GameAchievements();
    std::erase_if(g_achievements, [](const xam::Achievement& a) {
        return std::find(std::begin(kMultiplayerIds), std::end(kMultiplayerIds), a.id) != std::end(kMultiplayerIds);
    });
    std::stable_partition(g_achievements.begin(), g_achievements.end(),
                          [](const xam::Achievement& a) { return a.unlocked != 0; });
    g_achievement_names.clear();
    for (const xam::Achievement& a : g_achievements) {
        std::string name = a.name;
        for (char& c : name) c = cod3::Capital(c);
        g_achievement_names.push_back(std::move(name));
    }
    std::vector<O::Row> out{kAchievementCount};
    for (size_t i = 0; i < g_achievements.size(); i++) {
        out.push_back({O::Row::Heading, kFirstAchievement + g_achievements[i].id, g_achievement_names[i].c_str()});
    }
    out.push_back(kResetAchievements);
    return out;
}

std::string AchievementCount() {
    int earned = 0;
    int total = int(g_achievements.size());
    for (const xam::Achievement& a : g_achievements) {
        if (a.unlocked) earned++;
    }
    char text[32];
    std::snprintf(text, sizeof(text), "%d / %d (%d%%)", earned, total, total ? earned * 100 / total : 0);
    return text;
}

// broken into lines at spaces, as the line under the rows holds about 60 characters
std::string Wrapped(const std::string& text) {
    constexpr size_t kLineChars = 56;
    std::string out;
    size_t line = 0;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = std::min(text.find(' ', at), text.size());
        size_t word = end - at;
        if (line && line + 1 + word > kLineChars) {
            out += '\n';
            line = 0;
        } else if (line) {
            out += ' ';
            line++;
        }
        out.append(text, at, word);
        line += word;
        at = end + 1;
    }
    return out;
}

std::string AchievementDescription(const xam::Achievement& a) {
    bool hidden = !a.unlocked && !a.locked_description.empty();
    return Wrapped(hidden ? a.locked_description : a.description);
}

std::vector<O::Row> CategoryRows(int category) {
    std::vector<O::Row> out;
    int at = -1;
    for (const O::Row& r : O::Rows(g_page)) {
        if (r.kind == O::Row::Heading) at++;
        else if (at == category) out.push_back(r);
    }
    return out;
}

// a list's closing reset goes on the game's own Reset line
bool ResetDocked() {
    if (g_layout->reset_line < 0 || g_rows.empty()) return false;
    int id = g_rows.back().id;
    return id == kReset.id || id == kResetAchievements.id;
}

int ListSize() { return int(g_rows.size()) - int(ResetDocked()); }

int LineOf(int row) { return ResetDocked() && row == ListSize() ? g_layout->reset_line : row - g_first; }

// a line past the list stands for its last row
int RowOf(int line) {
    if (ResetDocked() && line == g_layout->reset_line) return ListSize();
    return std::max(std::min(g_first + line, ListSize() - 1), 0);
}

const O::Row& Current(uint32_t menu) { return g_rows[size_t(RowOf(Selected(menu)))]; }

// the controls' wording is Call of Duty 2's, the game's rows are capitals
std::string Capitals(std::string text) {
    if (g_page == O::Page::Controls)
        for (char& c : text) c = char(std::toupper(uint8_t(c)));
    return text;
}

uint32_t Panel(uint32_t menu) { return R32(menu + g_layout->panel); }

uint32_t Arrow(PPCContext& ctx, uint32_t menu, int pair, int side) {
    if (!g_layout->arrow_names) return R32(menu + g_layout->arrows + uint32_t(pair * 2 + side) * 4);
    char name[32];
    std::snprintf(name, sizeof(name), g_layout->arrow_names, pair + 1, side ? "right" : "left");
    return FindPanelPicture(ctx, Panel(menu), name);
}

bool Shown(PPCContext& ctx, uint32_t picture) { return uint8_t(CallSlot(ctx, picture, kShown)) != 0; }

void Hide(PPCContext& ctx, uint32_t picture) {
    g_hidden.push_back({picture, Shown(ctx, picture)});
    CallSlot(ctx, picture, kShow, 0);
}

// the level page shows its bars again on its own; hidden again each frame
void KeepHidden(PPCContext& ctx) {
    for (Hidden& h : g_hidden) {
        if (Shown(ctx, h.picture)) CallSlot(ctx, h.picture, kShow, 0);
    }
}

uint32_t PanelText(PPCContext& ctx, uint32_t menu, const char* name) {
    return FindPanelText(ctx, Panel(menu), name);
}

// Value arrows

constexpr double kLit = 1;
constexpr double kDim = 0.5;
constexpr uint64_t kLitMs = 100;
// a value's text stays this far from its arrows, whichever corner a picture is placed by
constexpr double kLeftRoom = 16;
constexpr double kRightRoom = 11;

using ArrowPair = std::array<uint32_t, 2>;  // left and right
std::unordered_map<uint32_t, std::vector<ArrowPair>> g_arrows;  // by panel, a line each, copies of the page's pair
uint64_t g_lit_until = 0;  // the stepped arrow is lit until then
int g_lit_side = 0;
double g_arrow_x[2] = {};  // left and right, the same for the whole list

// a panel made again has none of the copies
void EnsureArrows(PPCContext& ctx, uint32_t menu) {
    uint32_t panel = Panel(menu);
    std::vector<ArrowPair>& arrows = g_arrows[panel];
    if (!arrows.empty() && OnPanel(panel, arrows[0][0])) return;
    arrows.assign(size_t(g_layout->shown), ArrowPair{});
    for (ArrowPair& pair : arrows) {
        for (int side = 0; side < 2; side++) {
            pair[size_t(side)] = cod3::CopyPanelPicture(ctx, panel, Arrow(ctx, menu, g_layout->arrow_line, side));
        }
    }
}

void HideArrows(PPCContext& ctx, uint32_t menu) {
    const std::vector<ArrowPair>& arrows = g_arrows[Panel(menu)];
    if (arrows.empty() || !OnPanel(Panel(menu), arrows[0][0])) return;
    for (const ArrowPair& pair : arrows) {
        for (uint32_t arrow : pair) {
            if (arrow) CallSlot(ctx, arrow, kShow, 0);
        }
    }
}

bool ShownAsBar(const O::Row& row) { return g_layout->slider.edge && O::Slider(row) >= 0; }

bool LineSteps(int line) {
    int at = g_first + line;
    if (at >= ListSize()) return false;
    const O::Row& row = g_rows[size_t(at)];
    return row.kind == O::Row::Value && !ShownAsBar(row);
}

// further out when the text is wider
void MakeArrowRoom(PPCContext& ctx, uint32_t text) {
    static const uint32_t corner = mem::AllocSystem(8);
    StoreFloat(corner, GF(text + kTextX));
    ctx.f[1] = GF(text + kTextScaleX);
    CallSlot(ctx, text, kAlign, corner, corner + 4);
    double left = GF(corner);
    CallSlot(ctx, text, kTextWidth);
    g_arrow_x[0] = std::min(g_arrow_x[0], left - kLeftRoom);
    g_arrow_x[1] = std::max(g_arrow_x[1], left + ctx.f[1] + kRightRoom);
}

// where the page puts its own, or past the widest choice in the list
void SetArrowPlaces(PPCContext& ctx, uint32_t menu) {
    for (int side = 0; side < 2; side++) {
        CallSlot(ctx, Arrow(ctx, menu, g_layout->arrow_line, side), kPictureX);
        g_arrow_x[side] = ctx.f[1];
    }
    uint32_t text = R32(RowAt(g_values, 0) + kRowText);  // Show sets its own again
    for (const O::Row& row : g_rows) {
        if (row.kind != O::Row::Value || ShownAsBar(row)) continue;
        for (const std::string& choice : O::Choices(row)) {
            SetText(ctx, text, GameWords(Capitals(choice)));
            MakeArrowRoom(ctx, text);
        }
    }
}

void PlaceArrow(PPCContext& ctx, uint32_t menu, int line, int side) {
    uint32_t arrow = g_arrows[Panel(menu)][size_t(line)][size_t(side)];
    bool steps = LineSteps(line);
    if (!arrow) return;
    CallSlot(ctx, arrow, kShow, steps);
    if (!steps) return;
    double y = TextY(ctx, R32(RowAt(menu, line) + kRowText)) + g_value_drop;
    ctx.f[1] = g_arrow_x[side];
    ctx.f[2] = y;
    CallSlot(ctx, arrow, kSetPictureAt);
    bool lit = GetTickCount64() < g_lit_until && line == Selected(menu) && side == g_lit_side;
    ctx.f[1] = lit ? kLit : kDim;
    CallSlot(ctx, arrow, kSetAlpha);
}

// every value line's pair, level with its row; the stepped arrow lit for a moment
void PlaceArrows(PPCContext& ctx, uint32_t menu) {
    EnsureArrows(ctx, menu);
    for (int line = 0; line < g_layout->shown; line++) {
        for (int side = 0; side < 2; side++) PlaceArrow(ctx, menu, line, side);
    }
}

// the line shown as a bar, below 0 for none
int SliderLine() {
    int lines = std::min(g_layout->shown, ListSize() - g_first);
    for (int line = 0; line < lines; line++) {
        if (ShownAsBar(g_rows[size_t(g_first + line)])) return line;
    }
    return -1;
}

void UpdateSlider(PPCContext& ctx, uint32_t menu) {
    uint32_t panel = Panel(menu);
    int line = SliderLine();
    if (line < 0) return cod3::HideSlider(ctx, panel);
    double y = TextY(ctx, R32(RowAt(menu, line) + kRowText));
    cod3::PlaceSlider(ctx, panel, g_layout->slider, y, O::Slider(g_rows[size_t(g_first + line)]));
}

// a value text for each line, copied from the page's first
uint32_t MakeValues(PPCContext& ctx, uint32_t menu) {
    const PageLayout& l = *g_layout;
    uint32_t values = cod3::MakeRowsMenu(ctx, menu, l.shown, R8((l.values ? g_page_values : menu) + kStyle));
    uint32_t model = l.value_name ? PanelText(ctx, menu, l.value_name) : R32(menu + l.value_text);
    g_value_drop = l.value_name ? TextY(ctx, model) - TextY(ctx, R32(RowAt(menu, 0) + kRowText)) : 0;
    for (int i = 0; i < l.shown; i++) {
        uint32_t text = uint32_t(CallSlot(ctx, model, kCloneText));
        ctx.f[1] = TextY(ctx, R32(RowAt(menu, i) + kRowText)) + g_value_drop;
        CallSlot(ctx, text, kSetTextY);
        CallSlot(ctx, values, kAddRow, uint32_t(i), text, 1);
    }
    return values;
}

std::string Title() {
    std::string page = kPageNames[int(g_page)];
    if (g_category >= 0) return GameWords(page + " / " + Capitals(Categories()[size_t(g_category)].label));
    return GameWords("OPTIONS / " + page);
}

bool WantsKey() { return g_capture == Capture::Starting || g_capture == Capture::Waiting; }

// the line under the selected row's name
std::string Note(const O::Row& row) {
    if (WantsKey()) return GameWords("Press a key or mouse button. Escape cancels, Backspace clears.");
    if (O::Held()) return GameWords("Press Enter or A to apply.");
    if (row.kind == O::Row::Bind) return GameWords("Press Enter or A to change.");
    if (const xam::Achievement* a = AchievementOf(row)) return AchievementDescription(*a);
    return "";
}

std::string RowText(const O::Row& row, bool selected) {
    if (selected && WantsKey()) return GameWords("PRESS A KEY");
    if (const xam::Achievement* a = AchievementOf(row)) return GameWords(a->unlocked ? "UNLOCKED" : "LOCKED");
    if (row.id == kAchievementCount.id) return AchievementCount();
    if (ShownAsBar(row)) return "";
    return GameWords(Capitals(O::Text(row)));
}

// a row's name in the game's language; an achievement's is the game's own
std::string Label(const O::Row& row) {
    return AchievementOf(row) ? std::string(row.label) : GameWords(Capitals(row.label));
}

constexpr float kLineHeight = 3;  // at most, a row line's
constexpr float kBandHeight = 21;  // at most, a row's dark band, which spans the screen
constexpr float kBandWidth = 600;

void RestoreFaded() {
    for (const Faded& f : g_faded) W32(f.at, f.colour);
    g_faded.clear();
}

// the lines and dark bands below the last row shown, down to the panel's frame
void FadeBelow(PPCContext& ctx, uint32_t menu, float last_row) {
    RestoreFaded();
    uint32_t panel = Panel(menu);
    for (uint32_t i = 0; i < R32(panel + 8); i++) {
        uint32_t picture = R32(R32(panel) + i * 4);
        if (!Shown(ctx, picture)) continue;
        for (uint32_t q = 0; q < cod3::QuadCount(picture); q++) {
            cod3::Bounds b = cod3::QuadBounds(picture, q);
            bool line = b.bottom - b.top <= kLineHeight;
            bool band = b.bottom - b.top <= kBandHeight && b.right - b.left >= kBandWidth;
            if (!(line || band) || b.top <= last_row || b.bottom >= g_layout->frame_bottom) continue;
            for (uint32_t v = 0; v < 4; v++) {
                uint32_t at = cod3::QuadVertex(picture, q, v) + cod3::kVertexColour;
                g_faded.push_back({at, R32(at)});
                W32(at, R32(at) & 0x00FFFFFF);
            }
        }
    }
}

// a note on the help line, its first line where a single one goes: the game centres them there, over the frame
void SetHelpNote(PPCContext& ctx, uint32_t help, const std::string& note) {
    SetText(ctx, help, note);
    uint32_t count = R32(help + kLineCount);
    float drop = float(count - 1) * GF(help + kTextLineHeight) / 2;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t y = R32(help + kLines) + i * kLineBytes + kLineY;
        StoreFloat(y, GF(y) + drop);
    }
}

void Show(PPCContext& ctx, uint32_t menu) {
    const PageLayout& l = *g_layout;
    for (int i = 0; i < RowCount(menu); i++) {
        int at = g_first + i;
        const O::Row* r = i < l.shown && at < ListSize() ? &g_rows[size_t(at)] : nullptr;
        if (ResetDocked() && i == l.reset_line) r = &g_rows.back();
        uint32_t row = RowAt(menu, i);
        CallSlot(ctx, row, kSetRowText, GuestText(r ? Label(*r) : ""));
        CallSlot(ctx, row, kSetDisabled, !r);
        if (i >= l.shown) continue;
        uint32_t value = R32(RowAt(g_values, i) + kRowText);
        SetText(ctx, value, r ? RowText(*r, i == Selected(menu)) : "");
        if (LineSteps(i)) MakeArrowRoom(ctx, value);
    }
    int last = std::min(l.shown, ListSize() - g_first) - 1;
    if (last >= 0) FadeBelow(ctx, menu, float(TextY(ctx, R32(RowAt(menu, last) + kRowText))));
    const O::Row& current = Current(menu);
    bool steps = current.kind == O::Row::Value;
    PlaceArrows(ctx, menu);
    UpdateSlider(ctx, menu);
    SetText(ctx, PanelText(ctx, menu, l.title), Title());
    std::string note = Note(current);
    if (l.selected_text) SetText(ctx, R32(menu + l.selected_text), Label(current));
    if (l.instructions) SetText(ctx, R32(menu + l.instructions), note);
    if (!l.help) return;
    if (!l.instructions && !note.empty()) SetHelpNote(ctx, R32(menu + l.help), note);
    else CallSlot(ctx, R32(menu + l.help), kSetText, steps ? kChangeHelp : kSelectHelp);
}

void Select(PPCContext& ctx, uint32_t menu, int line) {
    CallSlot(ctx, menu, kSelect, uint32_t(line), 1);
    CallSlot(ctx, g_values, kSelect, uint32_t(line), 1);
}

void ShowRows(PPCContext& ctx, uint32_t menu, std::vector<O::Row> rows, int selected) {
    g_rows = std::move(rows);
    g_first = std::clamp(selected - (g_layout->shown - 1), 0, std::max(ListSize() - 1, 0));
    SetArrowPlaces(ctx, menu);
    Select(ctx, menu, LineOf(selected));
    Show(ctx, menu);
}

void OpenList(PPCContext& ctx, uint32_t menu, O::Page page, int selected) {
    g_page = page;
    g_category = -1;
    ShowRows(ctx, menu, Categories(), selected);
}

}  // namespace

void cod3::OpenPage(PPCContext& ctx, uint32_t menu, const PageLayout& layout, O::Page page) {
    g_taken = menu;
    g_layout = &layout;
    g_hidden.clear();  // of a page gone with its level
    g_faded.clear();
    for (const char* name : layout.bars) Hide(ctx, FindPanelPicture(ctx, Panel(menu), name));
    for (int pair = 0; pair < layout.arrow_pairs; pair++) {
        for (int side = 0; side < 2; side++) {
            if (uint32_t arrow = Arrow(ctx, menu, pair, side)) Hide(ctx, arrow);
        }
    }
    if (layout.values) g_page_values = R32(menu + layout.values);
    g_values = MakeValues(ctx, menu);
    if (layout.values) W32(menu + layout.values, g_values);
    // the game makes the help text one line long
    if (layout.help && !layout.instructions) CallSlot(ctx, R32(menu + layout.help), kSetMostLines, kHelpLines);
    OpenList(ctx, menu, page, 0);
}

void cod3::ClosePage(PPCContext& ctx, uint32_t menu) {
    const PageLayout& l = *g_layout;
    if (g_capture != Capture::Idle) cod3::keys::TakeKeys(false);
    g_capture = Capture::Idle;
    for (const Hidden& h : g_hidden) CallSlot(ctx, h.picture, kShow, h.shown);
    g_hidden.clear();
    RestoreFaded();
    HideArrows(ctx, menu);
    cod3::HideSlider(ctx, Panel(menu));
    if (l.values) W32(menu + l.values, g_page_values);
    cod3::DeleteRowsMenu(ctx, g_values);
    for (int i = 0; l.label_names && i < RowCount(menu); i++) {
        CallSlot(ctx, RowAt(menu, i), kSetRowText, R32(l.label_names + uint32_t(i) * 4));
        CallSlot(ctx, RowAt(menu, i), kSetDisabled, 0);
    }
    CallSlot(ctx, PanelText(ctx, menu, l.title), kSetText, l.title_name);
    g_taken = 0;
}

void cod3::MovePage(PPCContext& ctx, uint32_t menu, int step) {
    if (g_capture != Capture::Idle) return;
    int count = int(g_rows.size());
    int at = (RowOf(Selected(menu)) + step + count) % count;
    if (at < ListSize()) g_first = std::clamp(g_first, std::max(at - (g_layout->shown - 1), 0), at);
    Select(ctx, menu, LineOf(at));
    CallSlot(ctx, menu, kPlaySound);
    Show(ctx, menu);
}

void cod3::StepPage(PPCContext& ctx, uint32_t menu, int step) {
    if (Current(menu).kind != O::Row::Value) return;
    O::Step(Current(menu), step);
    g_lit_until = GetTickCount64() + kLitMs;
    g_lit_side = step > 0;
    Show(ctx, menu);
}

namespace {

// the mouse on the bar selects its row and sets it
void DragSlider(PPCContext& ctx, uint32_t menu) {
    int percent = cod3::DraggedSlider(Panel(menu));
    int line = SliderLine();
    if (percent < 0 || line < 0) return;
    const O::Row& row = g_rows[size_t(g_first + line)];
    if (line == Selected(menu) && percent == O::Slider(row)) return;
    Select(ctx, menu, line);
    O::Slide(row, percent);
    Show(ctx, menu);
}

// as Call of Duty 2 binds: the first key, then the alternate, a third starts over
void Bind(int action, uint8_t vk) {
    uint8_t first = cod3::keys::Key(action, 0);
    uint8_t second = cod3::keys::Key(action, 1);
    bool clear = vk == VK_BACK;
    if (!clear && first && !second && vk != first) return cod3::keys::Bind(action, vk, 1);
    if (clear || first) cod3::keys::Bind(action, 0, 1);
    cod3::keys::Bind(action, clear ? 0 : vk, 0);
}

void StartCapture(PPCContext& ctx, uint32_t menu) {
    cod3::keys::TakeKeys(true);
    g_capture = Capture::Starting;
    Show(ctx, menu);
}

void EndCapture(PPCContext& ctx, uint32_t menu) {
    PlayChangeSound(ctx);
    g_capture = Capture::Ending;
    Show(ctx, menu);
}

void PollCapture(PPCContext& ctx, uint32_t menu) {
    if (g_capture == Capture::Idle || cod3::MenuOpen()) return;
    if (GetForegroundWindow() != static_cast<HWND>(app::Window())) return;
    int notches = cod3::TakeWheel();
    uint8_t vk = cod3::keys::PressedKey();
    if (g_capture == Capture::Waiting) {
        if (notches) vk = notches > 0 ? cod3::keys::kWheelUp : cod3::keys::kWheelDown;
        if (!vk) return;
        if (vk != VK_ESCAPE) {
            Bind(Current(menu).id, vk);
            app::Save();
        }
        return EndCapture(ctx, menu);
    }
    if (vk) return;
    if (g_capture == Capture::Starting) {
        g_capture = Capture::Waiting;
        return;
    }
    cod3::TakeClick();  // the one that bound a mouse button
    cod3::keys::TakeKeys(false);
    g_capture = Capture::Idle;
    Show(ctx, menu);
}

uint32_t g_asking = 0;  // the menu

void ResetPage(PPCContext& ctx, uint8_t*) {
    O::Reset(g_page);
    if (g_asking == g_taken) Show(ctx, g_asking);
    ctx.r[3] = 1;
}

void AskToReset(PPCContext& ctx, uint32_t menu) {
    static const uint32_t reset = dispatch::HostThunk(ResetPage);
    g_asking = menu;
    std::string question = GameWords("Each setting will be restored to its default value. Are you sure?");
    cod3::AskYesNo(ctx, GuestText(question), reset);
}

void ResetAchievementsPage(PPCContext& ctx, uint8_t*) {
    xam::ResetAchievements();
    cod3::ForgetAwardedAchievements();
    ShowRows(ctx, g_asking, AchievementRows(), int(g_achievements.size()) + 1);
    ctx.r[3] = 1;
}

void AskToResetAchievements(PPCContext& ctx, uint32_t menu) {
    static const uint32_t reset = dispatch::HostThunk(ResetAchievementsPage);
    g_asking = menu;
    cod3::AskYesNo(ctx, GuestText(GameWords("Every achievement will be locked again. Are you sure?")), reset);
}

}  // namespace

void cod3::PickOnPage(PPCContext& ctx, uint32_t menu) {
    if (g_capture != Capture::Idle) return;
    PlayChangeSound(ctx);
    const O::Row& row = Current(menu);
    if (row.id == kReset.id) return AskToReset(ctx, menu);
    if (row.id == kResetAchievements.id) return AskToResetAchievements(ctx, menu);
    if (row.kind == O::Row::Bind) return StartCapture(ctx, menu);
    if (row.id == kAchievements.id) {
        g_category = RowOf(Selected(menu));
        return ShowRows(ctx, menu, AchievementRows(), 0);
    }
    if (g_category < 0) {
        g_category = RowOf(Selected(menu));
        return ShowRows(ctx, menu, CategoryRows(g_category), 0);
    }
    if (!O::Held()) return StepPage(ctx, menu, 1);
    O::Apply();
    Show(ctx, menu);
}

void cod3::BackOnPage(PPCContext& ctx, uint32_t menu) {
    if (WantsKey()) return EndCapture(ctx, menu);
    if (g_capture == Capture::Ending) return;
    if (g_category < 0) return g_layout->leave(ctx, menu);
    PlayChangeSound(ctx);
    O::DropHeld();
    OpenList(ctx, menu, g_page, g_category);
}

// the calibration's progress shows without a key press
void cod3::UpdatePage(PPCContext& ctx, uint32_t menu) {
    KeepHidden(ctx);
    PlaceArrows(ctx, menu);
    if (g_page == O::Page::Extended && g_category >= 0) Show(ctx, menu);
    DragSlider(ctx, menu);
    PollCapture(ctx, menu);
}

uint32_t cod3::RecompValues(uint32_t page) { return page && page == g_taken ? g_values : 0; }

uint32_t cod3::RecompArrow(uint32_t page, int line, int side) {
    if (!page || page != g_taken || line >= g_layout->shown || !LineSteps(line)) return 0;
    return g_arrows[Panel(page)][size_t(line)][size_t(side)];
}

bool cod3::ValueOpens(uint32_t page, int line) {
    if (page != g_taken) return R32(page) == kControlsMenu && line < kLayoutRows;
    return !g_rows.empty() && g_rows[size_t(RowOf(line))].kind == O::Row::Bind;
}

namespace {

constexpr uint32_t kFontHeight = 28;  // a font's, in texels
constexpr double kIconGap = 0.25;  // of the picture's width, between it and the label
constexpr uint32_t kLockedGrey = 0x707070;

// the page's line a row is on, below 0 for another menu's
int LineOfRow(uint32_t row) {
    for (int i = 0; i < RowCount(g_taken); i++) {
        if (RowAt(g_taken, i) == row) return i;
    }
    return -1;
}

const xam::Achievement* AchievementDrawn(bool& first) {
    uint32_t row = cod3::DrawingRow(first);
    int line = row && g_taken ? LineOfRow(row) : -1;
    int at = g_first + line;
    if (line < 0 || line >= g_layout->shown || at >= ListSize()) return nullptr;
    return AchievementOf(g_rows[size_t(at)]);
}

}  // namespace

// (font, text, f1 x, f2 y, f3 z, r8 colour, f4 x scale, f5 y scale): a picture as tall as the line, dimmed while locked
void cod3::AddAchievementRowIcon(PPCContext& ctx) {
    bool first = false;
    const xam::Achievement* a = AchievementDrawn(first);
    if (!a || !a->image) return;
    PPCContext saved = ctx;
    double height = R32(uint32_t(saved.r[3]) + kFontHeight) * saved.f[5];
    ScreenBox box{saved.f[1], saved.f[2], height * Narrow(), height};
    uint32_t alpha = uint32_t(saved.r[8]) & 0xFF000000;
    uint32_t colour = alpha | (a->unlocked ? 0xFFFFFF : kLockedGrey);
    if (first) AddAchievementPicture(ctx, a->image, box, colour, saved.f[3]);
    ctx = saved;
    ctx.f[1] += box.width * (1 + kIconGap);
}
