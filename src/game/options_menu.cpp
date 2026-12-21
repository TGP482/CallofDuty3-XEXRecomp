// Recomp Settings, Mouse and Keyboard and Extended Controls in the main menu's options menu, on the fifth row its
// panel has spare and two copied below it, and in the pause menu (pause_menu.cpp). Achievements are a category of
// Recomp Settings. The page is the game's controls page, or in a level its options page, with its rows, values and
// input replaced.
#include "common/options_menu.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cstdio>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/app.h"
#include "common/achievement_popup.h"
#include "common/achievement_sync.h"
#include "common/dialog.h"
#include "common/keys.h"
#include "common/menu.h"
#include "common/menu_mouse.h"
#include "common/menu_slider.h"
#include "common/mouse.h"
#include "common/panel_rows.h"
#include "common/translations.h"
#include "common/widescreen.h"
#include "core/log.h"
#include "cpu/dispatch.h"
#include "kernel/memory.h"
#include "xam/xam.h"
#include "xdk/hle.h"

using kernel::CallGuest;
using kernel::R16;
using kernel::R32;
using kernel::R8;
using kernel::W32;

PPC_EXTERN_FUNC(__imp__sub_824BC070);
PPC_EXTERN_FUNC(__imp__sub_824C3190);
PPC_EXTERN_FUNC(__imp__sub_824C41B8);
PPC_EXTERN_FUNC(__imp__sub_824C4218);
PPC_EXTERN_FUNC(__imp__sub_824C4278);
PPC_EXTERN_FUNC(__imp__sub_824C3248);
PPC_EXTERN_FUNC(__imp__sub_824C3A80);
PPC_EXTERN_FUNC(__imp__sub_824C3C08);
PPC_EXTERN_FUNC(__imp__sub_824C3D90);
PPC_EXTERN_FUNC(__imp__sub_824CCC10);
PPC_EXTERN_FUNC(__imp__sub_824CCC68);
PPC_EXTERN_FUNC(__imp__sub_824CCD40);
PPC_EXTERN_FUNC(__imp__sub_824CD1A0);
PPC_EXTERN_FUNC(__imp__sub_824DA8A8);
PPC_EXTERN_FUNC(__imp__sub_824DB638);
PPC_EXTERN_FUNC(__imp__sub_824DC1C0);
PPC_EXTERN_FUNC(__imp__sub_824E6020);
PPC_EXTERN_FUNC(__imp__sub_824E6588);
PPC_EXTERN_FUNC(__imp__sub_824EE128);
PPC_EXTERN_FUNC(__imp__sub_824F07B0);
PPC_EXTERN_FUNC(__imp__sub_824E2948);
PPC_EXTERN_FUNC(__imp__sub_824ED298);

namespace {

namespace O = cod3::options;
using cod3::AddRowBelow;
using cod3::FindPanelPicture;
using cod3::FindPanelText;
using cod3::GameWords;
using cod3::OnPanel;
using cod3::PanelRow;

constexpr uint32_t kControlsPage = 4;  // menus of the front end
constexpr uint32_t kLevelOptions = 1;  // and of a level
constexpr uint32_t kChangeMenu = 0x10;  // its vtable slot, (menu, player)

// a menu
constexpr uint32_t kRows = 0x04;
constexpr uint32_t kSystem = 0x08;
constexpr uint32_t kStyle = 0x33;  // a byte
constexpr uint32_t kSelected = 0x22;
constexpr uint32_t kRowCount = 0x26;
constexpr uint32_t kHeld = 0x32;  // a byte, the button held
constexpr uint32_t kAddRow = 0x10;  // vtable slots, (index, text, delete the text with the row)
constexpr uint32_t kPlaySound = 0x1C;
constexpr uint32_t kSelect = 0xA4;  // (row, 1)
constexpr uint32_t kSetStyle = 0xBC;
constexpr uint32_t kMenuBytes = 0x38;

constexpr uint32_t kMenus = 0x04;  // a menu system's

// the options menu
constexpr uint32_t kOptionsRows = 4;  // the game's, the recomp's rows come after them, one a page
constexpr uint32_t kRecompRow = kOptionsRows;
constexpr uint32_t kPageRows = 3;
constexpr uint32_t kHubRows = kOptionsRows + kPageRows;
constexpr uint32_t kOptionsPanel = 0x3C;
constexpr uint32_t kOptionsSelected = 0x48;  // the text naming the selected row
constexpr uint32_t kOptionsInstructions = 0x50;
constexpr uint32_t kSparePictures[] = {0x82070084, 0x82070078};  // bkg_line_04, bkg_row_05
// the panel has parts for five rows; the sixth and seventh copy the fifth's, a row lower each
constexpr const char* kFourthParts[] = {"text_option_04", "bkg_row_04", "bkg_line_03"};
constexpr const char* kFifthParts[] = {"text_option_05", "bkg_row_05", "bkg_line_04"};
// under the rows, a row lower to make room for the seventh
constexpr const char* kDescriptionTexts[] = {"text_option_selected", "text_option_instructions"};
constexpr const char* kDescriptionPicture = "bkg_detail_02";

// the page in each, where its parts are
struct Layout {
    uint32_t vtable;
    uint32_t home;  // the menu Back goes to, and the row of the first page there
    uint32_t home_row;
    int shown;  // lines a list fills
    uint32_t values;  // a menu of value texts beside the page's own
    uint32_t value_text;  // the one the recomp's are copied from
    uint32_t arrows;  // a left and a right picture a value
    int arrow_pairs;
    int arrow_line;  // the pair every line's arrows are copied from
    uint32_t help;
    uint32_t selected_text;  // 0 for none
    uint32_t instructions;
    const char* title;
    uint32_t title_name;
    uint32_t label_names;
    std::span<const char* const> bars;  // hidden while it shows the recomp's
    float frame_bottom;  // the panel's lines from here down frame it, those above split its rows
    int reset_line;  // the game's own Reset, centred below the list; below 0 for none
    cod3::SliderParts slider;
};
constexpr const char* kFrontBars[] = {"slot_03_gauge_back", "slot_03_gauge_fill", "slot_03_gauge_edge",
                                      "slot_04_gauge_back", "slot_04_gauge_fill", "slot_04_gauge_edge"};
constexpr const char* kLevelBars[] = {"HSensProgbar1", "HSensProgbar2", "VSensProgBar1",
                                      "VSensProgbar2", "MusicVolProgbar", "MusicVolumeProgbar2",
                                      "bkg_detail_07"};  // the three bars' tracks
// the controls page of the options menu; the panel has no arrows for lines 0 to 3
constexpr Layout kFront{0x82072094, 0xE, 4, 8, 0x50, 0x54, 0x74, 8, 4, 0x3C, 0x48, 0x4C,
                        "text_title_main", 0x8207009C, 0x82064810, kFrontBars, 300, -1,
                        {"slot_03_gauge_edge", "slot_03_gauge_back", "slot_03_gauge_fill"}};
// the pause menu's options, its last two lines are Reset and Back further down
constexpr Layout kLevel{0x82071B24, 0, 5, 9, 0x3C, 0x40, 0x58, 6, 0, 0x94, 0, 0,
                        "AdvancedOptions", 0x8206FEA4, 0x8206462C, kLevelBars, 365, 9,
                        {"MusicVolProgbar", "bkg_detail_07", "MusicVolumeProgbar2"}};
constexpr uint32_t kPanel = 0x38;
constexpr int kLayoutRows = 2;  // stick and button layout, the game's rows that open a page
constexpr uint32_t kSelectHelp = 0x8206FC3C;  // FEMENU_OP_HELPBAR
constexpr uint32_t kChangeHelp = 0x8206FFE4;  // FEMENU_HELPBAR_LRSELECT

// a row
constexpr uint32_t kRowText = 0x10;
constexpr uint32_t kSetDisabled = 0x20;
constexpr uint32_t kSetRowText = 0x30;

// texts and pictures, vtable slots
constexpr uint32_t kTextY = 0x30;
constexpr uint32_t kShown = 0x38;
constexpr uint32_t kShow = 0x3C;
constexpr uint32_t kSetText = 0x84;  // (name, or the text itself), copied
constexpr uint32_t kSetAlpha = 0x88;
constexpr uint32_t kSetTextY = 0x9C;
constexpr uint32_t kSetPictureAt = 0x9C;  // (x, y)
constexpr uint32_t kPictureX = 0xAC;
constexpr uint32_t kPictureY = 0xB0;
constexpr uint32_t kCloneText = 0x120;
constexpr uint32_t kSetMostLines = 0x164;  // of a text of several lines, which cuts those past them

// a text of several lines
constexpr uint32_t kTextLineHeight = 0x7C;
constexpr uint32_t kLineCount = 0x88;
constexpr uint32_t kLines = 0x90;
constexpr uint32_t kLineBytes = 0x20;
constexpr uint32_t kLineY = 0x08;
constexpr uint32_t kHelpLines = 2;  // the longest achievement description's, wrapped

constexpr uint32_t kFindText = 0x824D07D0;  // (panel, name)
constexpr uint32_t kFindPicture = 0x824DFC70;
constexpr uint32_t kAlloc = 0x820CC1D0;
constexpr uint32_t kFree = 0x820CC468;
constexpr uint32_t kMakeMenu = 0x824CE638;  // (menu, system, rows, x, y, 8, 0)
constexpr uint32_t kDeleteRows = 0x824D74E8;
// (handle out, entity, name, 0, 0, 0, place, velocity, four floats)
constexpr uint32_t kStartSound = 0x82487DC8;
constexpr uint32_t kSoundEntity = 0x82A2A2C4;
constexpr uint32_t kSoundDefault = 0x825D121C;  // each of the floats
constexpr uint32_t kNowhere = 0x82065610;       // a zero vector
constexpr uint32_t kChangeSound = 0x8206FAA0;   // the one the game plays as a menu opens

constexpr uint8_t kLeft = 0x10;  // buttons
constexpr uint8_t kRight = 0x20;

// each page's name, by O::Page
constexpr const char* kPageNames[] = {"RECOMP SETTINGS", "MOUSE AND KEYBOARD", "EXTENDED CONTROLS"};
constexpr const char* kPageNotes[] = {"Configure display, graphics and other PC options.",
                                      "Configure mouse options and key bindings.",
                                      "Configure vibration and gyro aiming."};

// rows of a list that are no category
constexpr O::Row kReset{O::Row::Heading, -3, "RESET TO DEFAULT"};
constexpr O::Row kAchievements{O::Row::Heading, -4, "ACHIEVEMENTS"};
// and of the achievements' list, whose others are the achievements by id past kFirstAchievement
constexpr O::Row kAchievementCount{O::Row::Heading, -5, "SINGLE PLAYER"};
constexpr O::Row kResetAchievements{O::Row::Heading, -6, "RESET ACHIEVEMENTS"};
constexpr int kFirstAchievement = 1000;
constexpr uint16_t kMultiplayerIds[] = {53, 54, 55, 56, 60, 63, 66, 68, 72};  // ranked matches, left off

bool g_open = false;  // asked for, the page shows it as it opens
O::Page g_open_page = O::Page::Settings;  // the list it opens on
uint32_t g_taken = 0;  // the page showing it
const Layout* g_layout = &kFront;
uint32_t g_values = 0;  // the recomp's value texts, in place of the page's own
uint32_t g_page_values = 0;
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

uint64_t CallSlot(PPCContext& ctx, uint32_t object, uint32_t slot, uint32_t a = 0, uint32_t b = 0, uint32_t c = 0) {
    return CallGuest(ctx, R32(R32(object) + slot), {object, a, b, c});
}

// good until the next one
uint32_t GuestText(std::string_view text) {
    constexpr size_t kBytes = 256;
    static const uint32_t at = mem::AllocSystem(kBytes);
    char* out = reinterpret_cast<char*>(kernel::HostPtr(at));
    out[text.copy(out, kBytes - 1)] = 0;
    return at;
}

void SetText(PPCContext& ctx, uint32_t text, std::string_view characters) {
    CallSlot(ctx, text, kSetText, GuestText(characters));
}

// between the page's own lists, where no menu opens
void PlayChangeSound(PPCContext& ctx) {
    static const uint32_t handle = mem::AllocSystem(4);
    for (int i = 1; i <= 4; i++) ctx.f[i] = GF(kSoundDefault);
    CallGuest(ctx, kStartSound, {handle, R32(kSoundEntity), kChangeSound, 0, 0, 0, kNowhere, kNowhere});
}

uint32_t RowAt(uint32_t menu, int index) { return R32(R32(menu + kRows) + uint32_t(index) * 4); }

int RowCount(uint32_t menu) { return int16_t(R16(menu + kRowCount)); }

int Selected(uint32_t menu) { return int16_t(R16(menu + kSelected)); }

void ChangeMenu(PPCContext& ctx, uint32_t from, uint32_t to) { CallSlot(ctx, R32(from + kSystem), kChangeMenu, to); }

// Options menu

double TextY(PPCContext& ctx, uint32_t text) {
    CallSlot(ctx, text, kTextY);
    return ctx.f[1];
}

PanelRow FindRow(PPCContext& ctx, uint32_t panel, const char* const (&parts)[3]) {
    return {FindPanelText(ctx, panel, parts[0]),
            {FindPanelPicture(ctx, panel, parts[1]), FindPanelPicture(ctx, panel, parts[2])}};
}

// the text and box under the rows, lowered by a row
void MoveDescription(PPCContext& ctx, uint32_t panel, double row) {
    for (const char* name : kDescriptionTexts) {
        uint32_t text = FindPanelText(ctx, panel, name);
        CallSlot(ctx, text, kTextY);
        ctx.f[1] += row;
        CallSlot(ctx, text, kSetTextY);
    }
    uint32_t box = FindPanelPicture(ctx, panel, kDescriptionPicture);
    CallSlot(ctx, box, kPictureY);
    double y = ctx.f[1] + row;
    CallSlot(ctx, box, kPictureX);
    ctx.f[2] = y;
    CallSlot(ctx, box, kSetPictureAt);
}

void AddRecompRows(PPCContext& ctx, uint32_t menu) {
    uint32_t panel = R32(menu + kOptionsPanel);
    PanelRow fourth = FindRow(ctx, panel, kFourthParts);
    PanelRow fifth = FindRow(ctx, panel, kFifthParts);
    CallSlot(ctx, menu, kAddRow, kRecompRow, fifth.text, 0);
    CallSlot(ctx, RowAt(menu, kRecompRow), kSetRowText, GuestText(GameWords(kPageNames[0])));
    for (uint32_t name : kSparePictures) {
        CallSlot(ctx, uint32_t(CallGuest(ctx, kFindPicture, {panel, name})), kShow, 1);
    }
    PanelRow sixth = AddRowBelow(ctx, menu, panel, fifth, fourth, kRecompRow + 1, GameWords(kPageNames[1]).c_str());
    AddRowBelow(ctx, menu, panel, sixth, fifth, kRecompRow + 2, GameWords(kPageNames[2]).c_str());
    MoveDescription(ctx, panel, TextY(ctx, fifth.text) - TextY(ctx, fourth.text));
}

void DescribeRecompRows(PPCContext& ctx, uint32_t menu) {
    uint32_t page = uint32_t(Selected(menu)) - kRecompRow;
    if (page >= kPageRows) return;
    SetText(ctx, R32(menu + kOptionsSelected), GameWords(kPageNames[page]));
    SetText(ctx, R32(menu + kOptionsInstructions), GameWords(kPageNotes[page]));
}

// Page

std::vector<O::Row> Categories() {
    std::vector<O::Row> out;
    for (const O::Row& r : O::Rows(g_page))
        if (r.kind == O::Row::Heading) out.push_back(r);
    if (g_page == O::Page::Settings) out.push_back(kAchievements);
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
    g_achievements = xam::Achievements();
    std::erase_if(g_achievements, [](const xam::Achievement& a) {
        return std::find(std::begin(kMultiplayerIds), std::end(kMultiplayerIds), a.id) != std::end(kMultiplayerIds);
    });
    std::stable_partition(g_achievements.begin(), g_achievements.end(),
                          [](const xam::Achievement& a) { return a.unlocked != 0; });
    g_achievement_names.clear();
    for (const xam::Achievement& a : g_achievements) {
        std::string name = a.name;
        for (char& c : name) c = char(std::toupper(uint8_t(c)));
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

uint32_t Arrow(uint32_t menu, int pair, int side) {
    return R32(menu + g_layout->arrows + uint32_t(pair * 2 + side) * 4);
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
    return uint32_t(CallGuest(ctx, kFindText, {R32(menu + kPanel), GuestText(name)}));
}

// Value arrows

constexpr double kLit = 1;
constexpr double kDim = 0.5;
constexpr uint64_t kLitMs = 100;
// a value's text stays this far from its arrows, whichever corner a picture is placed by
constexpr double kLeftRoom = 16;
constexpr double kRightRoom = 11;

using ArrowPair = std::array<uint32_t, 2>;  // left and right
std::vector<ArrowPair> g_front_arrows;  // a line each, copies of the page's pair on its panel
std::vector<ArrowPair> g_level_arrows;
uint64_t g_lit_until = 0;  // the stepped arrow is lit until then
int g_lit_side = 0;

std::vector<ArrowPair>& Arrows() { return g_layout == &kLevel ? g_level_arrows : g_front_arrows; }

// a panel made again has none of the copies
void EnsureArrows(PPCContext& ctx, uint32_t menu) {
    uint32_t panel = R32(menu + kPanel);
    std::vector<ArrowPair>& arrows = Arrows();
    if (!arrows.empty() && OnPanel(panel, arrows[0][0])) return;
    arrows.assign(size_t(g_layout->shown), ArrowPair{});
    for (ArrowPair& pair : arrows) {
        for (int side = 0; side < 2; side++) {
            pair[size_t(side)] = cod3::CopyPanelPicture(ctx, panel, Arrow(menu, g_layout->arrow_line, side));
        }
    }
}

void HideArrows(PPCContext& ctx, uint32_t menu) {
    if (Arrows().empty() || !OnPanel(R32(menu + kPanel), Arrows()[0][0])) return;
    for (const ArrowPair& pair : Arrows()) {
        for (uint32_t arrow : pair) {
            if (arrow) CallSlot(ctx, arrow, kShow, 0);
        }
    }
}

bool LineSteps(int line) {
    int at = g_first + line;
    if (at >= ListSize()) return false;
    const O::Row& row = g_rows[size_t(at)];
    return row.kind == O::Row::Value && O::Slider(row) < 0;
}

// where the page puts that side's arrow, further out when the line's value is wider
double ArrowX(PPCContext& ctx, uint32_t menu, int line, int side) {
    CallSlot(ctx, Arrow(menu, g_layout->arrow_line, side), kPictureX);
    double x = ctx.f[1];
    float left = 0;
    float right = 0;
    if (!cod3::RowTextSpan(RowAt(g_values, line), left, right)) return x;
    return side ? std::max(x, right + kRightRoom) : std::min(x, left - kLeftRoom);
}

void PlaceArrow(PPCContext& ctx, uint32_t menu, int line, int side) {
    uint32_t arrow = Arrows()[size_t(line)][size_t(side)];
    bool steps = LineSteps(line);
    if (!arrow) return;
    CallSlot(ctx, arrow, kShow, steps);
    if (!steps) return;
    double y = TextY(ctx, R32(RowAt(menu, line) + kRowText));
    ctx.f[1] = ArrowX(ctx, menu, line, side);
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
        if (O::Slider(g_rows[size_t(g_first + line)]) >= 0) return line;
    }
    return -1;
}

void UpdateSlider(PPCContext& ctx, uint32_t menu) {
    uint32_t panel = R32(menu + kPanel);
    int line = SliderLine();
    if (line < 0) return cod3::HideSlider(ctx, panel);
    double y = TextY(ctx, R32(RowAt(menu, line) + kRowText));
    cod3::PlaceSlider(ctx, panel, g_layout->slider, y, O::Slider(g_rows[size_t(g_first + line)]));
}

// a value text for each line, copied from the page's first
uint32_t MakeValues(PPCContext& ctx, uint32_t menu) {
    uint32_t values = uint32_t(CallGuest(ctx, kAlloc, {kMenuBytes}));
    CallGuest(ctx, kMakeMenu, {values, R32(menu + kSystem), uint32_t(g_layout->shown), 0x140, 0xF0, 8, 0});
    CallSlot(ctx, values, kSetStyle, R8(g_page_values + kStyle));
    uint32_t model = R32(menu + g_layout->value_text);
    for (int i = 0; i < g_layout->shown; i++) {
        uint32_t text = uint32_t(CallSlot(ctx, model, kCloneText));
        CallSlot(ctx, R32(RowAt(menu, i) + kRowText), kTextY);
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
    if (O::Slider(row) >= 0) return "";
    return GameWords(Capitals(O::Text(row)));
}

// a row's name in the game's language; an achievement's is the game's own
std::string Label(const O::Row& row) {
    return AchievementOf(row) ? std::string(row.label) : GameWords(Capitals(row.label));
}

// a panel picture's quads: four vertices of x, y, u, v and colour from +0x10
constexpr uint32_t kQuads = 0x20;
constexpr uint32_t kQuadCount = 0x28;
constexpr uint32_t kVertices = 0x10;
constexpr uint32_t kVertexBytes = 20;
constexpr uint32_t kVertexColour = 16;
constexpr float kLineHeight = 3;  // at most, a row line's
constexpr float kBandHeight = 21;  // at most, a row's dark band, which spans the screen
constexpr float kBandWidth = 600;

float VertexFloat(uint32_t quad, uint32_t vertex, uint32_t offset) {
    return std::bit_cast<float>(R32(quad + kVertices + vertex * kVertexBytes + offset));
}

void RestoreFaded() {
    for (const Faded& f : g_faded) W32(f.at, f.colour);
    g_faded.clear();
}

// the lines and dark bands below the last row shown, down to the panel's frame
void FadeBelow(PPCContext& ctx, uint32_t menu, float last_row) {
    RestoreFaded();
    uint32_t panel = R32(menu + kPanel);
    for (uint32_t i = 0; i < R32(panel + 8); i++) {
        uint32_t picture = R32(R32(panel) + i * 4);
        if (!Shown(ctx, picture)) continue;
        for (uint32_t q = 0; q < R32(picture + kQuadCount); q++) {
            uint32_t quad = R32(R32(picture + kQuads) + q * 4);
            float top = VertexFloat(quad, 0, 4);
            float bottom = top;
            float left = VertexFloat(quad, 0, 0);
            float right = left;
            for (uint32_t v = 1; v < 4; v++) {
                top = std::min(top, VertexFloat(quad, v, 4));
                bottom = std::max(bottom, VertexFloat(quad, v, 4));
                left = std::min(left, VertexFloat(quad, v, 0));
                right = std::max(right, VertexFloat(quad, v, 0));
            }
            bool line = bottom - top <= kLineHeight;
            bool band = bottom - top <= kBandHeight && right - left >= kBandWidth;
            if (!(line || band) || top <= last_row || bottom >= g_layout->frame_bottom) continue;
            for (uint32_t v = 0; v < 4; v++) {
                uint32_t at = quad + kVertices + v * kVertexBytes + kVertexColour;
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
        W32(y, std::bit_cast<uint32_t>(GF(y) + drop));
    }
}

void Show(PPCContext& ctx, uint32_t menu) {
    const Layout& l = *g_layout;
    for (int i = 0; i < RowCount(menu); i++) {
        int at = g_first + i;
        const O::Row* r = i < l.shown && at < ListSize() ? &g_rows[size_t(at)] : nullptr;
        if (ResetDocked() && i == l.reset_line) r = &g_rows.back();
        uint32_t row = RowAt(menu, i);
        CallSlot(ctx, row, kSetRowText, GuestText(r ? Label(*r) : ""));
        CallSlot(ctx, row, kSetDisabled, !r);
        if (i < l.shown) SetText(ctx, R32(RowAt(g_values, i) + kRowText), r ? RowText(*r, i == Selected(menu)) : "");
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
    Select(ctx, menu, LineOf(selected));
    Show(ctx, menu);
}

void OpenList(PPCContext& ctx, uint32_t menu, O::Page page, int selected) {
    g_page = page;
    g_category = -1;
    ShowRows(ctx, menu, Categories(), selected);
}

void Open(PPCContext& ctx, uint32_t menu) {
    g_taken = menu;
    g_layout = R32(menu) == kLevel.vtable ? &kLevel : &kFront;
    for (const char* name : g_layout->bars) {
        uint32_t bar = uint32_t(CallGuest(ctx, kFindPicture, {R32(menu + kPanel), GuestText(name)}));
        Hide(ctx, bar);
    }
    for (int pair = 0; pair < g_layout->arrow_pairs; pair++) {
        for (int side = 0; side < 2; side++) Hide(ctx, Arrow(menu, pair, side));
    }
    g_page_values = R32(menu + g_layout->values);
    g_values = MakeValues(ctx, menu);
    W32(menu + g_layout->values, g_values);
    // the game makes the help text one line long
    if (!g_layout->instructions) CallSlot(ctx, R32(menu + g_layout->help), kSetMostLines, kHelpLines);
    OpenList(ctx, menu, g_open_page, 0);
}

// the page as the game made it, its values come back as it opens
void Close(PPCContext& ctx, uint32_t menu) {
    const Layout& l = *g_layout;
    if (g_capture != Capture::Idle) cod3::keys::TakeKeys(false);
    g_capture = Capture::Idle;
    for (const Hidden& h : g_hidden) CallSlot(ctx, h.picture, kShow, h.shown);
    g_hidden.clear();
    RestoreFaded();
    HideArrows(ctx, menu);
    cod3::HideSlider(ctx, R32(menu + kPanel));
    W32(menu + l.values, g_page_values);
    CallGuest(ctx, kDeleteRows, {g_values});
    CallGuest(ctx, kFree, {g_values});
    for (int i = 0; i < RowCount(menu); i++) {
        CallSlot(ctx, RowAt(menu, i), kSetRowText, R32(l.label_names + uint32_t(i) * 4));
        CallSlot(ctx, RowAt(menu, i), kSetDisabled, 0);
    }
    CallSlot(ctx, PanelText(ctx, menu, l.title), kSetText, l.title_name);
    g_taken = 0;
}

// back to the menu it was opened from, on its row
void Leave(PPCContext& ctx, uint32_t menu) {
    uint32_t system = R32(menu + kSystem);
    const Layout& l = *g_layout;
    Close(ctx, menu);
    ChangeMenu(ctx, menu, l.home);
    if (!std::exchange(g_open, false)) return;  // the options menu's own enter selected it
    CallSlot(ctx, R32(R32(system + kMenus) + l.home * 4), kSelect, l.home_row + uint32_t(g_open_page), 1);
}

// to the row beside it, round from the last to the first
void Move(PPCContext& ctx, uint32_t menu, int step) {
    if (g_capture != Capture::Idle) return;
    int count = int(g_rows.size());
    int at = (RowOf(Selected(menu)) + step + count) % count;
    if (at < ListSize()) g_first = std::clamp(g_first, std::max(at - (g_layout->shown - 1), 0), at);
    Select(ctx, menu, LineOf(at));
    CallSlot(ctx, menu, kPlaySound);
    Show(ctx, menu);
}

void Step(PPCContext& ctx, uint32_t menu, int step) {
    if (Current(menu).kind != O::Row::Value) return;
    O::Step(Current(menu), step);
    g_lit_until = GetTickCount64() + kLitMs;
    g_lit_side = step > 0;
    Show(ctx, menu);
}

// the mouse on the bar selects its row and sets it
void DragSlider(PPCContext& ctx, uint32_t menu) {
    int percent = cod3::DraggedSlider(R32(menu + kPanel));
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
    Show(ctx, g_asking);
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

void Activate(PPCContext& ctx, uint32_t menu) {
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
    if (!O::Held()) return Step(ctx, menu, 1);
    O::Apply();
    Show(ctx, menu);
}

void Back(PPCContext& ctx, uint32_t menu) {
    if (WantsKey()) return EndCapture(ctx, menu);
    if (g_capture == Capture::Ending) return;
    if (g_category < 0) return Leave(ctx, menu);
    PlayChangeSound(ctx);
    O::DropHeld();
    OpenList(ctx, menu, g_page, g_category);
}

// the calibration's progress shows without a key press
void UpdateFrame(PPCContext& ctx, uint32_t menu) {
    KeepHidden(ctx);
    PlaceArrows(ctx, menu);
    if (g_page == O::Page::Extended && g_category >= 0) Show(ctx, menu);
    DragSlider(ctx, menu);
    PollCapture(ctx, menu);
}

}  // namespace

void cod3::OpenRecompPage(PPCContext& ctx, uint32_t pause_menu, int page) {
    g_open = true;
    g_open_page = O::Page(page);
    ChangeMenu(ctx, pause_menu, kLevelOptions);
}

uint32_t cod3::RecompValues(uint32_t page) { return page && page == g_taken ? g_values : 0; }

bool cod3::ValueOpens(uint32_t page, int line) {
    if (page != g_taken) return R32(page) == kFront.vtable && line < kLayoutRows;
    return !g_rows.empty() && g_rows[size_t(RowOf(line))].kind == O::Row::Bind;
}

// (options menu, menu system): its constructor, given room for the recomp's rows
PPC_FUNC(sub_824DA8A8) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824DA8A8(ctx, base);
    cod3::MakeRoom(ctx, menu, kHubRows);
}

// (options menu, panel): makes its rows
PPC_FUNC(sub_824E2948) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824E2948(ctx, base);
    AddRecompRows(ctx, menu);
}

// (options menu, menu before): opens on that menu's row
PPC_FUNC(sub_824ED298) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824ED298(ctx, base);
    if (!std::exchange(g_open, false)) return;
    CallSlot(ctx, menu, kSelect, kRecompRow + uint32_t(g_open_page), 1);
    DescribeRecompRows(ctx, menu);
}

// (options menu): up, then down
PPC_FUNC(sub_824C3248) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824C3248(ctx, base);
    DescribeRecompRows(ctx, menu);
}

PPC_FUNC(sub_824C3190) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824C3190(ctx, base);
    DescribeRecompRows(ctx, menu);
}

// (options menu, row): the row picked
PPC_FUNC(sub_824BC070) {
    uint32_t page = uint32_t(ctx.r[4]) - kRecompRow;
    if (page >= kPageRows) return __imp__sub_824BC070(ctx, base);
    g_open = true;
    g_open_page = O::Page(page);
    ChangeMenu(ctx, uint32_t(ctx.r[3]), kControlsPage);
}

// The pages' own, where the recomp's is shown

namespace {

bool Taken(PPCContext& ctx) { return g_taken && uint32_t(ctx.r[3]) == g_taken; }

// (page, menu before): opens, the recomp's if asked for
void Enter(PPCContext& ctx, uint8_t* base, PPCFunc* own) {
    uint32_t menu = uint32_t(ctx.r[3]);
    uint64_t before = ctx.r[4];
    if (g_taken == menu) Close(ctx, menu);  // left some other way
    ctx.r[3] = menu;
    ctx.r[4] = before;
    own(ctx, base);
    if (g_open) Open(ctx, menu);
}

// a held button's repeat: up and down move, left and right step any value
void Repeat(PPCContext& ctx, uint8_t* base, PPCFunc* own) {
    uint32_t menu = uint32_t(ctx.r[3]);
    uint8_t held = R8(menu + kHeld);
    if (!Taken(ctx) || (held != kLeft && held != kRight)) return own(ctx, base);
    Step(ctx, menu, held == kRight ? 1 : -1);
}

}  // namespace

PPC_FUNC(sub_824DB638) { Enter(ctx, base, __imp__sub_824DB638); }
PPC_FUNC(sub_824E6588) { Enter(ctx, base, __imp__sub_824E6588); }

PPC_FUNC(sub_824C3D90) { Repeat(ctx, base, __imp__sub_824C3D90); }
PPC_FUNC(sub_824C4278) { Repeat(ctx, base, __imp__sub_824C4278); }

// up, then down
PPC_FUNC(sub_824C3C08) {
    if (!Taken(ctx)) return __imp__sub_824C3C08(ctx, base);
    Move(ctx, uint32_t(ctx.r[3]), -1);
}

PPC_FUNC(sub_824C3A80) {
    if (!Taken(ctx)) return __imp__sub_824C3A80(ctx, base);
    Move(ctx, uint32_t(ctx.r[3]), 1);
}

PPC_FUNC(sub_824C4218) {
    if (!Taken(ctx)) return __imp__sub_824C4218(ctx, base);
    Move(ctx, uint32_t(ctx.r[3]), -1);
}

PPC_FUNC(sub_824C41B8) {
    if (!Taken(ctx)) return __imp__sub_824C41B8(ctx, base);
    Move(ctx, uint32_t(ctx.r[3]), 1);
}

// (page, right): left or right
PPC_FUNC(sub_824CCD40) {
    if (!Taken(ctx)) return __imp__sub_824CCD40(ctx, base);
    Step(ctx, uint32_t(ctx.r[3]), uint8_t(ctx.r[4]) ? 1 : -1);
}

PPC_FUNC(sub_824DC1C0) {
    if (!Taken(ctx)) return __imp__sub_824DC1C0(ctx, base);
    Step(ctx, uint32_t(ctx.r[3]), uint8_t(ctx.r[4]) ? 1 : -1);
}

// (page, row): the row picked
PPC_FUNC(sub_824CCC10) {
    if (!Taken(ctx)) return __imp__sub_824CCC10(ctx, base);
    Activate(ctx, uint32_t(ctx.r[3]));
}

PPC_FUNC(sub_824E6020) {
    if (!Taken(ctx)) return __imp__sub_824E6020(ctx, base);
    Activate(ctx, uint32_t(ctx.r[3]));
}

// back
PPC_FUNC(sub_824CCC68) {
    if (!Taken(ctx)) return __imp__sub_824CCC68(ctx, base);
    Back(ctx, uint32_t(ctx.r[3]));
}

PPC_FUNC(sub_824F07B0) {
    if (!Taken(ctx)) return __imp__sub_824F07B0(ctx, base);
    Back(ctx, uint32_t(ctx.r[3]));
}

// (page, f1 seconds): its frame
PPC_FUNC(sub_824CD1A0) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824CD1A0(ctx, base);
    if (menu == g_taken) UpdateFrame(ctx, menu);
}

PPC_FUNC(sub_824EE128) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824EE128(ctx, base);
    if (menu == g_taken) UpdateFrame(ctx, menu);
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
