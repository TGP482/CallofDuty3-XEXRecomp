// Recomp Settings in the game's options menu, on the fifth row its panel has spare. It opens on a list of categories,
// Mouse and Keyboard a list of its own among them, then a category's rows. The page is the game's controls page with
// its rows and input replaced.
#include "common/options_menu.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <bit>
#include <cctype>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/app.h"
#include "common/dialog.h"
#include "common/keys.h"
#include "common/menu.h"
#include "common/mouse.h"
#include "cpu/dispatch.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::CallGuest;
using kernel::R16;
using kernel::R32;
using kernel::R8;
using kernel::W16;
using kernel::W32;

PPC_EXTERN_FUNC(__imp__sub_824BC070);
PPC_EXTERN_FUNC(__imp__sub_824C3190);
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
PPC_EXTERN_FUNC(__imp__sub_824E2948);
PPC_EXTERN_FUNC(__imp__sub_824ED298);

namespace {

namespace O = cod3::options;

constexpr uint32_t kControlsPage = 4;  // menus of the front end
constexpr uint32_t kOptionsMenu = 0xE;
constexpr uint32_t kChangeMenu = 0x10;  // its vtable slot, (menu, player)

// a menu
constexpr uint32_t kRows = 0x04;
constexpr uint32_t kSystem = 0x08;
constexpr uint32_t kSelected = 0x22;
constexpr uint32_t kRowCount = 0x26;
constexpr uint32_t kHeld = 0x32;  // a byte, the button held
constexpr uint32_t kAddRow = 0x10;  // vtable slots, (index, text, delete the text with the row)
constexpr uint32_t kPlaySound = 0x1C;
constexpr uint32_t kSelect = 0xA4;  // (row, 1)

// the options menu
constexpr uint32_t kOptionsRows = 4;  // the game's, the recomp's row comes after them
constexpr uint32_t kOptionsPanel = 0x3C;
constexpr uint32_t kOptionsSelected = 0x48;  // the text naming the selected row
constexpr uint32_t kOptionsInstructions = 0x50;
constexpr uint32_t kSparePictures[] = {0x82070084, 0x82070078};  // bkg_line_04, bkg_row_05

// the controls page
constexpr uint32_t kPanel = 0x38;
constexpr uint32_t kHelpBar = 0x3C;
constexpr uint32_t kTitle = 0x40;
constexpr uint32_t kSelectedText = 0x48;
constexpr uint32_t kInstructions = 0x4C;
constexpr uint32_t kValues = 0x50;  // a menu beside its own
constexpr uint32_t kValueTexts = 0x54;
constexpr uint32_t kArrows = 0x74;  // a left and a right picture a row
constexpr uint32_t kArrowTimer = 0xD0;
constexpr int kShown = 8;
constexpr int kLayoutRows = 2;  // stick and button layout, the game's rows that open a page
constexpr int kFirstGauge = 2;  // two rows have a bar in place of a value
constexpr int kFirstArrows = 4;  // the rows above have none in the panel
constexpr const char* kGauges[] = {"slot_03_gauge_back", "slot_03_gauge_fill", "slot_03_gauge_edge",
                                   "slot_04_gauge_back", "slot_04_gauge_fill", "slot_04_gauge_edge"};
constexpr uint32_t kLabelNames = 0x82064810;
constexpr uint32_t kTitleName = 0x8207009C;
constexpr uint32_t kSelectHelp = 0x8206FC3C;  // FEMENU_OP_HELPBAR
constexpr uint32_t kChangeHelp = 0x8206FFE4;  // FEMENU_HELPBAR_LRSELECT

// a row
constexpr uint32_t kRowText = 0x10;
constexpr uint32_t kDelete = 0x00;  // vtable slots
constexpr uint32_t kSetDisabled = 0x20;
constexpr uint32_t kSetRowText = 0x30;

// texts and pictures, vtable slots
constexpr uint32_t kTextY = 0x30;
constexpr uint32_t kShow = 0x3C;
constexpr uint32_t kSetText = 0x84;  // (name, or the text itself), copied
constexpr uint32_t kSetAlpha = 0x88;
constexpr uint32_t kSetTextY = 0x9C;
constexpr uint32_t kSetPictureAt = 0x9C;  // (x, y)
constexpr uint32_t kPictureX = 0xAC;
constexpr uint32_t kCloneText = 0x120;

constexpr uint32_t kFindText = 0x824D07D0;  // (panel, name)
constexpr uint32_t kFindPicture = 0x824DFC70;
constexpr uint32_t kAlloc = 0x820CC1D0;
constexpr uint32_t kFree = 0x820CC468;
// (handle out, entity, name, 0, 0, 0, place, velocity, four floats)
constexpr uint32_t kStartSound = 0x82487DC8;
constexpr uint32_t kSoundEntity = 0x82A2A2C4;
constexpr uint32_t kSoundDefault = 0x825D121C;  // each of the floats
constexpr uint32_t kNowhere = 0x82065610;       // a zero vector
constexpr uint32_t kChangeSound = 0x8206FAA0;   // the one the game plays as a menu opens

constexpr uint8_t kLeft = 0x10;  // buttons
constexpr uint8_t kRight = 0x20;

constexpr char kName[] = "RECOMP SETTINGS";

// rows of a list that are no category
constexpr O::Row kControls{O::Row::Heading, -2, "MOUSE AND KEYBOARD"};
constexpr O::Row kReset{O::Row::Heading, -3, "RESET TO DEFAULT"};

bool g_open = false;
O::Page g_page = O::Page::Settings;
int g_category = -1;  // in the page's list, below 0 while that list is shown
std::vector<O::Row> g_rows;  // shown now
int g_first = 0;  // the one the first line shows

// a bind waits until the key that started it is up, then for its key, then until that one is up
enum class Capture { Idle, Starting, Waiting, Ending };
Capture g_capture = Capture::Idle;

uint64_t CallSlot(PPCContext& ctx, uint32_t object, uint32_t slot, uint32_t a = 0, uint32_t b = 0, uint32_t c = 0) {
    return CallGuest(ctx, R32(R32(object) + slot), {object, a, b, c});
}

// good until the next one
uint32_t GuestText(std::string_view text) {
    constexpr size_t kBytes = 128;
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

int Selected(uint32_t menu) { return int16_t(R16(menu + kSelected)); }

void ChangeMenu(PPCContext& ctx, uint32_t from, uint32_t to) { CallSlot(ctx, R32(from + kSystem), kChangeMenu, to); }

// Options menu

void AddRecompRow(PPCContext& ctx, uint32_t menu) {
    uint32_t panel = R32(menu + kOptionsPanel);
    uint32_t text = uint32_t(CallGuest(ctx, kFindText, {panel, GuestText("text_option_05")}));
    CallSlot(ctx, menu, kAddRow, kOptionsRows, text, 0);
    CallSlot(ctx, RowAt(menu, kOptionsRows), kSetRowText, GuestText(kName));
    for (uint32_t name : kSparePictures) {
        CallSlot(ctx, uint32_t(CallGuest(ctx, kFindPicture, {panel, name})), kShow, 1);
    }
}

void DescribeRecompRow(PPCContext& ctx, uint32_t menu) {
    if (Selected(menu) != int(kOptionsRows)) return;
    SetText(ctx, R32(menu + kOptionsSelected), kName);
    SetText(ctx, R32(menu + kOptionsInstructions), "Configure display, graphics and other PC options.");
}

// Page

std::vector<O::Row> Categories() {
    std::vector<O::Row> out;
    for (const O::Row& r : O::Rows(g_page))
        if (r.kind == O::Row::Heading) out.push_back(r);
    if (g_page == O::Page::Settings) out.push_back(kControls);
    out.push_back(kReset);
    return out;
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

const O::Row& Current(uint32_t menu) { return g_rows[size_t(g_first + Selected(menu))]; }

// the controls' wording is Call of Duty 2's, the game's rows are capitals
std::string Capitals(std::string text) {
    if (g_page == O::Page::Controls)
        for (char& c : text) c = char(std::toupper(uint8_t(c)));
    return text;
}

uint32_t Arrow(uint32_t menu, int row, int side) { return R32(menu + kArrows + uint32_t(row * 2 + side) * 4); }

// one pair serves every row
void MoveArrows(PPCContext& ctx, uint32_t menu, int row) {
    CallSlot(ctx, R32(RowAt(menu, row) + kRowText), kTextY);
    double y = ctx.f[1];
    for (int side = 0; side < 2; side++) {
        uint32_t arrow = Arrow(menu, kFirstArrows, side);
        CallSlot(ctx, arrow, kPictureX);
        ctx.f[2] = y;
        CallSlot(ctx, arrow, kSetPictureAt);
    }
}

void ShowArrows(PPCContext& ctx, uint32_t menu, int row, bool shown) {
    for (int side = 0; side < 2; side++) CallSlot(ctx, Arrow(menu, row, side), kShow, shown);
}

void ShowGauges(PPCContext& ctx, uint32_t menu, bool shown) {
    for (const char* name : kGauges) {
        uint32_t picture = uint32_t(CallGuest(ctx, kFindPicture, {R32(menu + kPanel), GuestText(name)}));
        CallSlot(ctx, picture, kShow, shown);
    }
}

// the rows with a bar get a value text too, the row above's moved down
void AddValueTexts(PPCContext& ctx, uint32_t menu) {
    uint32_t values = R32(menu + kValues);
    for (int i = kFirstGauge; i < kFirstArrows; i++) {
        uint32_t at = menu + kValueTexts + uint32_t(i) * 4;
        if (R32(at)) continue;
        uint32_t text = uint32_t(CallSlot(ctx, R32(at - 4), kCloneText));
        CallSlot(ctx, R32(RowAt(menu, i) + kRowText), kTextY);
        CallSlot(ctx, text, kSetTextY);
        CallSlot(ctx, RowAt(values, i), kDelete, 1);
        CallSlot(ctx, values, kAddRow, uint32_t(i), text, 1);
        W32(at, text);
    }
}

std::string Title() {
    std::string page = g_page == O::Page::Controls ? kControls.label : kName;
    if (g_category >= 0) return page + " / " + Capitals(Categories()[size_t(g_category)].label);
    return (g_page == O::Page::Controls ? std::string(kName) : "OPTIONS") + " / " + page;
}

bool WantsKey() { return g_capture == Capture::Starting || g_capture == Capture::Waiting; }

// the line under the selected row's name
const char* Note(const O::Row& row) {
    if (WantsKey()) return "Press a key or mouse button. Escape cancels, Backspace clears.";
    if (O::Held()) return "Press Enter or A to apply.";
    if (row.kind == O::Row::Bind) return "Press Enter or A to change.";
    return "";
}

std::string RowText(const O::Row& row, bool selected) {
    return selected && WantsKey() ? "PRESS A KEY" : Capitals(O::Text(row));
}

void Show(PPCContext& ctx, uint32_t menu) {
    for (int i = 0; i < kShown; i++) {
        size_t at = size_t(g_first + i);
        const O::Row* r = at < g_rows.size() ? &g_rows[at] : nullptr;
        uint32_t row = RowAt(menu, i);
        CallSlot(ctx, row, kSetRowText, GuestText(r ? Capitals(r->label) : ""));
        CallSlot(ctx, row, kSetDisabled, !r);
        SetText(ctx, R32(menu + kValueTexts + uint32_t(i) * 4), r ? RowText(*r, i == Selected(menu)) : "");
    }
    const O::Row& current = Current(menu);
    bool steps = current.kind == O::Row::Value;
    ShowArrows(ctx, menu, kFirstArrows, steps);
    if (steps) MoveArrows(ctx, menu, Selected(menu));
    SetText(ctx, R32(menu + kTitle), Title());
    SetText(ctx, R32(menu + kSelectedText), Capitals(current.label));
    SetText(ctx, R32(menu + kInstructions), Note(current));
    CallSlot(ctx, R32(menu + kHelpBar), kSetText, steps ? kChangeHelp : kSelectHelp);
}

void Select(PPCContext& ctx, uint32_t menu, int line) {
    CallSlot(ctx, menu, kSelect, uint32_t(line), 1);
    CallSlot(ctx, R32(menu + kValues), kSelect, uint32_t(line), 1);
}

void ShowRows(PPCContext& ctx, uint32_t menu, std::vector<O::Row> rows, int selected) {
    g_rows = std::move(rows);
    g_first = std::max(selected - (kShown - 1), 0);
    Select(ctx, menu, selected - g_first);
    Show(ctx, menu);
}

void OpenList(PPCContext& ctx, uint32_t menu, O::Page page, int selected) {
    g_page = page;
    g_category = -1;
    ShowRows(ctx, menu, Categories(), selected);
}

void Open(PPCContext& ctx, uint32_t menu) {
    ShowGauges(ctx, menu, false);
    for (int row = kFirstArrows; row < kShown; row++) ShowArrows(ctx, menu, row, false);
    AddValueTexts(ctx, menu);
    OpenList(ctx, menu, O::Page::Settings, 0);
}

// the controls page as the game loaded it, its values come back as it opens
void Close(PPCContext& ctx, uint32_t menu) {
    ShowGauges(ctx, menu, true);
    for (int row = kFirstArrows; row < kShown; row++) ShowArrows(ctx, menu, row, true);
    MoveArrows(ctx, menu, kFirstArrows);
    for (int i = kFirstGauge; i < kFirstArrows; i++) SetText(ctx, R32(menu + kValueTexts + uint32_t(i) * 4), "");
    for (int i = 0; i < kShown; i++) {
        CallSlot(ctx, RowAt(menu, i), kSetRowText, R32(kLabelNames + uint32_t(i) * 4));
        CallSlot(ctx, RowAt(menu, i), kSetDisabled, 0);
    }
    CallSlot(ctx, R32(menu + kTitle), kSetText, kTitleName);
}

// to the row beside it, round from the last to the first
void Move(PPCContext& ctx, uint32_t menu, int step) {
    if (g_capture != Capture::Idle) return;
    int count = int(g_rows.size());
    int at = (g_first + Selected(menu) + step + count) % count;
    g_first = std::clamp(g_first, std::max(at - (kShown - 1), 0), at);
    Select(ctx, menu, at - g_first);
    CallSlot(ctx, menu, kPlaySound);
    Show(ctx, menu);
}

void Step(PPCContext& ctx, uint32_t menu, int step) {
    constexpr double kLit = 1;
    constexpr double kDim = 0.5;
    if (Current(menu).kind != O::Row::Value) return;
    O::Step(Current(menu), step);
    for (int side = 0; side < 2; side++) {
        ctx.f[1] = (side == 1) == (step > 0) ? kLit : kDim;
        CallSlot(ctx, Arrow(menu, kFirstArrows, side), kSetAlpha);
    }
    W32(menu + kArrowTimer, std::bit_cast<uint32_t>(0.1f));  // seconds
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
    cod3::AskYesNo(ctx, GuestText("Each setting will be restored to its default value. Are you sure?"), reset);
}

void Activate(PPCContext& ctx, uint32_t menu) {
    if (g_capture != Capture::Idle) return;
    PlayChangeSound(ctx);
    const O::Row& row = Current(menu);
    if (row.id == kReset.id) return AskToReset(ctx, menu);
    if (row.id == kControls.id) return OpenList(ctx, menu, O::Page::Controls, 0);
    if (row.kind == O::Row::Bind) return StartCapture(ctx, menu);
    if (g_category < 0) {
        g_category = g_first + Selected(menu);
        return ShowRows(ctx, menu, CategoryRows(g_category), 0);
    }
    if (!O::Held()) return Step(ctx, menu, 1);
    O::Apply();
    Show(ctx, menu);
}

void Back(PPCContext& ctx, uint32_t menu) {
    if (WantsKey()) return EndCapture(ctx, menu);
    if (g_capture == Capture::Ending) return;
    if (g_category < 0 && g_page == O::Page::Settings) {
        Close(ctx, menu);
        return ChangeMenu(ctx, menu, kOptionsMenu);
    }
    PlayChangeSound(ctx);
    O::DropHeld();
    if (g_category >= 0) return OpenList(ctx, menu, g_page, g_category);
    g_page = O::Page::Settings;
    OpenList(ctx, menu, g_page, int(Categories().size()) - 2);  // Mouse and Keyboard, above the reset
}

}  // namespace

bool cod3::ControlsRowOpens(int line) {
    if (!g_open) return line < kLayoutRows;
    size_t at = size_t(g_first + line);
    return at < g_rows.size() && g_rows[at].kind == O::Row::Bind;
}

// (options menu, menu system): its constructor, given room for one more row
PPC_FUNC(sub_824DA8A8) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824DA8A8(ctx, base);
    constexpr uint32_t kBytes = (kOptionsRows + 1) * 4;
    uint32_t rows = uint32_t(CallGuest(ctx, kAlloc, {kBytes}));
    std::memset(kernel::HostPtr(rows), 0, kBytes);
    CallGuest(ctx, kFree, {R32(menu + kRows)});
    W32(menu + kRows, rows);
    W16(menu + kRowCount, uint16_t(kOptionsRows + 1));
}

// (options menu, panel): makes its rows
PPC_FUNC(sub_824E2948) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824E2948(ctx, base);
    AddRecompRow(ctx, menu);
}

// (options menu, menu before): opens on that menu's row
PPC_FUNC(sub_824ED298) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824ED298(ctx, base);
    if (!std::exchange(g_open, false)) return;
    CallSlot(ctx, menu, kSelect, kOptionsRows, 1);
    DescribeRecompRow(ctx, menu);
}

// (options menu): up, then down
PPC_FUNC(sub_824C3248) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824C3248(ctx, base);
    DescribeRecompRow(ctx, menu);
}

PPC_FUNC(sub_824C3190) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824C3190(ctx, base);
    DescribeRecompRow(ctx, menu);
}

// (options menu, row): the row picked
PPC_FUNC(sub_824BC070) {
    if (uint32_t(ctx.r[4]) != kOptionsRows) return __imp__sub_824BC070(ctx, base);
    g_open = true;
    ChangeMenu(ctx, uint32_t(ctx.r[3]), kControlsPage);
}

// (controls page, menu before): opens
PPC_FUNC(sub_824DB638) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824DB638(ctx, base);
    if (g_open) Open(ctx, menu);
}

// (controls page): up, then down
PPC_FUNC(sub_824C3C08) {
    if (!g_open) return __imp__sub_824C3C08(ctx, base);
    Move(ctx, uint32_t(ctx.r[3]), -1);
}

PPC_FUNC(sub_824C3A80) {
    if (!g_open) return __imp__sub_824C3A80(ctx, base);
    Move(ctx, uint32_t(ctx.r[3]), 1);
}

// (controls page, right): left or right
PPC_FUNC(sub_824CCD40) {
    if (!g_open) return __imp__sub_824CCD40(ctx, base);
    Step(ctx, uint32_t(ctx.r[3]), uint8_t(ctx.r[4]) ? 1 : -1);
}

// (controls page): a held button's repeat, left and right only on the bars
PPC_FUNC(sub_824C3D90) {
    uint32_t menu = uint32_t(ctx.r[3]);
    uint8_t held = R8(menu + kHeld);
    if (!g_open || (held != kLeft && held != kRight)) return __imp__sub_824C3D90(ctx, base);
    Step(ctx, menu, held == kRight ? 1 : -1);
}

// (controls page, row): the row picked
PPC_FUNC(sub_824CCC10) {
    if (!g_open) return __imp__sub_824CCC10(ctx, base);
    Activate(ctx, uint32_t(ctx.r[3]));
}

// (controls page): back
PPC_FUNC(sub_824CCC68) {
    if (!g_open) return __imp__sub_824CCC68(ctx, base);
    Back(ctx, uint32_t(ctx.r[3]));
}

// (controls page, f1 seconds): its frame
PPC_FUNC(sub_824CD1A0) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824CD1A0(ctx, base);
    if (g_open) PollCapture(ctx, menu);
}
