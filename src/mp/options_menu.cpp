// Recomp Settings, Mouse and Keyboard and Extended Controls in multiplayer, on the controls page of the main menu's
// options or the pause menu's (options_page.cpp). That menu gets rows and a vtable of the recomp's until it closes.
// Their rows in the main menu's options are here too, the pause menu's in pause_menu.cpp.
#include "common/options_menu.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>

#include "common/menu_parts.h"
#include "common/options_page.h"
#include "common/panel_rows.h"
#include "common/translations.h"
#include "cpu/dispatch.h"

using kernel::CallGuest;
using kernel::R16;
using kernel::R32;
using kernel::R8;
using kernel::W16;
using kernel::W32;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_OptionsMenu));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_ListBox));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_OptionsPanel));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_OptionsEnter));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_OptionsUp));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_OptionsDown));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_OptionsPick));

namespace {

using namespace cod3;

constexpr uint32_t kDialogs = 0x82C6B2BC;  // one per client
constexpr uint32_t kDialogShown = 0x5C;  // its vtable slot

// a menu system
constexpr uint32_t kMenus = 0x04;
constexpr uint32_t kFrontControls = 0x15;  // menus of the front end
constexpr uint32_t kFrontOptions = 0x1C;
constexpr uint32_t kLevelOptions = 7;  // and of a level
constexpr uint32_t kMenuBefore = 0x18;  // vtable slots, (-1)
constexpr uint32_t kChangeMenu = 0x1C;  // (menu)
constexpr uint32_t kOpenMenu = 0x28;    // (menu), Back returns to the one open now

// a menu
constexpr uint32_t kSystem = 0x08;
constexpr uint32_t kHeld = 0x32;    // a byte, the button held
constexpr uint32_t kHelp = 0x3C;
constexpr uint32_t kPanel = 0x48;
constexpr uint32_t kSplit = 0x4C;   // not 0 in a split screen, which has a panel of its own
constexpr uint32_t kClient = 0x50;
constexpr uint32_t kSplitPanel = 0x54;

// its vtable slots
constexpr uint32_t kAddRow = 0x10;  // (index, text, delete the text with the row)
constexpr uint32_t kDraw = 0x50;
constexpr uint32_t kFrame = 0x5C;   // f1 seconds
constexpr uint32_t kLeave = 0x74;   // (menu after)
constexpr uint32_t kVtableBytes = 0x104;

constexpr uint32_t kDelete = 0x00;  // a row's, (1)
constexpr uint32_t kCloneText = 0x130;  // a text's
constexpr uint32_t kSetText = 0x84;

constexpr uint32_t kFrontTitle = 0x8206E66C;  // FEMENU_OP_CONTROLS_TITLE
constexpr uint32_t kLevelTitle = 0x8206D95C;  // MPGAME_CONTROLLER
constexpr uint32_t kHelpName = 0x8206D92C;   // MPFRONTEND_HELP_SELECT_BACK_MOVEUD

constexpr const char* kFrontBars[] = {"slot_03_gauge_back", "slot_03_gauge_fill", "slot_03_gauge_edge",
                                      "slot_04_gauge_back", "slot_04_gauge_fill", "slot_04_gauge_edge"};
constexpr const char* kLevelBars[] = {"slot_03_gauge_use", "slot_03_gauge_back_a", "slot_03_gauge_back_b",
                                      "slot_04_gauge_use", "slot_04_gauge_back_a", "slot_04_gauge_back_b"};
constexpr const char* kSplitBars[] = {"scroll_detail_01", "scroll_detail_02", "scroll_indicator_reference",
                                      "scroll_indicator", "scroll_arrow_up",  "scroll_arrow_down"};

// what the menu had
struct Own {
    uint32_t menu = 0;
    uint32_t vtable = 0;
    uint32_t rows = 0;
    uint16_t row_count = 0;
    uint16_t selected = 0;
    bool split = false;
} g_own;

void Close(PPCContext& ctx, uint32_t menu) {
    ClosePage(ctx, menu);
    CallSlot(ctx, R32(menu + kHelp), kSetText, kHelpName);
    for (int i = 0; i < RowCount(menu); i++) CallSlot(ctx, RowAt(menu, i), kDelete, 1);
    CallGuest(ctx, SYM(Game_Free), {R32(menu + kRows)});
    W32(menu, g_own.vtable);
    W32(menu + kRows, g_own.rows);
    W16(menu + kRowCount, g_own.row_count);
    W16(menu + kSelected, g_own.selected);
    g_own = {};
}

void LeaveLevel(PPCContext& ctx, uint32_t menu) {
    Close(ctx, menu);
    CallSlot(ctx, R32(menu + kSystem), kMenuBefore, uint32_t(-1));
}

void SelectPageRow(PPCContext& ctx, uint32_t menu);

void LeaveFront(PPCContext& ctx, uint32_t menu) {
    uint32_t system = R32(menu + kSystem);
    Close(ctx, menu);
    CallSlot(ctx, system, kChangeMenu, kFrontOptions);
    SelectPageRow(ctx, R32(R32(system + kMenus) + kFrontOptions * 4));
}

// The menu's own, while it shows the recomp's

void Draw(PPCContext& ctx, uint8_t*) {
    uint32_t menu = uint32_t(ctx.r[3]);
    CallGuest(ctx, R32(g_own.vtable + kDraw), {menu});
    // a split screen's dialog takes the panel's place
    if (g_own.split && uint8_t(CallSlot(ctx, R32(kDialogs + R32(menu + kClient) * 4), kDialogShown))) return;
    CallSlot(ctx, RecompValues(menu), kDraw);
}

void Frame(PPCContext& ctx, uint8_t*) {
    uint32_t menu = uint32_t(ctx.r[3]);
    CallGuest(ctx, R32(g_own.vtable + kFrame), {menu});
    UpdatePage(ctx, menu);
}

// closed some other way, as when the match ends
void LeaveOwn(PPCContext& ctx, uint8_t*) {
    uint32_t menu = uint32_t(ctx.r[3]);
    uint32_t after = uint32_t(ctx.r[4]);
    Close(ctx, menu);
    CallSlot(ctx, menu, kLeave, after);
}

void Up(PPCContext& ctx, uint8_t*) { MovePage(ctx, uint32_t(ctx.r[3]), -1); }
void Down(PPCContext& ctx, uint8_t*) { MovePage(ctx, uint32_t(ctx.r[3]), 1); }
void Left(PPCContext& ctx, uint8_t*) { StepPage(ctx, uint32_t(ctx.r[3]), -1); }
void Right(PPCContext& ctx, uint8_t*) { StepPage(ctx, uint32_t(ctx.r[3]), 1); }
void Pick(PPCContext& ctx, uint8_t*) { PickOnPage(ctx, uint32_t(ctx.r[3])); }
void Back(PPCContext& ctx, uint8_t*) { BackOnPage(ctx, uint32_t(ctx.r[3])); }

void Repeat(PPCContext& ctx, uint8_t* base) {
    switch (R8(uint32_t(ctx.r[3]) + kHeld)) {
        case 0x04: return Up(ctx, base);
        case 0x08: return Down(ctx, base);
        case 0x10: return Left(ctx, base);
        case 0x20: return Right(ctx, base);
    }
}

struct Method {
    uint32_t slot;
    PPCFunc* call;
};
constexpr Method kMethods[] = {{kDraw, Draw}, {kFrame, Frame}, {kLeave, LeaveOwn}, {0x80, Up},   {0x84, Down},
                               {0x88, Left},  {0x8C, Right},   {0x90, Pick},       {0x94, Back}, {0xF8, Repeat}};

// the menu's with those replaced
uint32_t PageVtable(uint32_t own) {
    static std::unordered_map<uint32_t, uint32_t> vtables;
    uint32_t& made = vtables[own];
    if (made) return made;
    made = mem::AllocSystem(kVtableBytes);
    std::memcpy(kernel::HostPtr(made), kernel::HostPtr(own), kVtableBytes);
    for (const Method& m : kMethods) W32(made + m.slot, dispatch::HostThunk(m.call));
    return made;
}

// a page, and the panel's labels its rows are copied from
struct Host {
    PageLayout layout;
    const char* labels;
    int rows;
};
constexpr Host kFront{{
    .panel = kPanel,
    .shown = 8,
    .value_name = "slot_01_text_b",
    .arrow_names = "slot_%02d_arrow_%s",
    .arrow_pairs = 8,
    .arrow_line = 4,  // the lines above have none
    .help = kHelp,
    .selected_text = 0x54,
    .instructions = 0x5C,
    .title = "text_title_main",
    .title_name = kFrontTitle,
    .bars = kFrontBars,
    .frame_bottom = 300,
    .slider = {"slot_03_gauge_edge", "slot_03_gauge_back", "slot_03_gauge_fill"},
    .leave = LeaveFront,
}, "slot_%02d_text_a", 8};
constexpr Host kLevel{{
    .panel = kPanel,
    .shown = 9,
    .value_name = "slot_01_text_spec",
    .arrow_names = "slot_%02d_arrow_%s",
    .arrow_pairs = 9,
    .help = kHelp,
    .title = "text_title",
    .title_name = kLevelTitle,
    .bars = kLevelBars,
    .frame_bottom = 342,
    .reset_line = 9,
    .slider = {"slot_04_gauge_back_a", "slot_04_gauge_back_b", "slot_04_gauge_use"},
    .leave = LeaveLevel,
}, "slot_%02d_text_option", 10};
// a value goes below its label
constexpr Host kSplitLevel{{
    .panel = kSplitPanel,
    .shown = 4,
    .value_name = "option_01_text_edit",
    .arrow_names = "option_%02d_arrow_%s",
    .arrow_pairs = 4,
    .title = "text_title",
    .title_name = kLevelTitle,
    .bars = kSplitBars,
    .leave = LeaveLevel,
}, "option_%02d_text_title", 4};

// plain rows on copies of the panel's labels, in place of the game's settings
void TakeMenu(PPCContext& ctx, uint32_t menu, const Host& host) {
    g_own = {menu, R32(menu), 0, R16(menu + kRowCount), R16(menu + kSelected), &host == &kSplitLevel};
    g_own.rows = SwapRows(ctx, menu, g_own.row_count);
    W16(menu + kRowCount, uint16_t(host.rows));
    for (int i = 0; i < host.rows; i++) {
        char name[32];
        std::snprintf(name, sizeof(name), host.labels, i + 1);
        uint32_t label = FindPanelText(ctx, R32(menu + host.layout.panel), name);
        CallSlot(ctx, menu, kAddRow, uint32_t(i), uint32_t(CallSlot(ctx, label, kCloneText)), 1);
    }
    W32(menu, PageVtable(g_own.vtable));
}

// Main menu's options, whose rows are a UIListBox

constexpr int kOptionsRows = 4;  // the game's, the recomp's come after them
constexpr int kPageRows = 3;
constexpr int kHubRows = kOptionsRows + kPageRows;
constexpr uint32_t kLocked = 0x30;  // a byte
constexpr uint32_t kOptionName = 0x58;  // texts under the rows
constexpr uint32_t kOptionNote = 0x60;
constexpr uint32_t kNoteWidth = 0x208;
constexpr uint32_t kList = 0x64;
constexpr uint32_t kMenuUp = 0xE8;  // vtable slots
constexpr uint32_t kMenuDown = 0xEC;

// the list
constexpr uint32_t kLines = 0x04;
constexpr uint32_t kLineBytes = 0x10;
constexpr uint32_t kCellKind = 0x00;
constexpr uint32_t kTextCell = 1;
constexpr uint32_t kCellTexts = 0x0C;
constexpr uint32_t kTop = 0x60;   // the row on its first line
constexpr uint32_t kLine = 0x64;  // the selected one
constexpr uint32_t kListSelect = 0x10;  // vtable slots
constexpr uint32_t kListUp = 0x14;
constexpr uint32_t kListDown = 0x18;

// texts and pictures, vtable slots
constexpr uint32_t kShow = 0x3C;
constexpr uint32_t kSetTextY = 0x9C;
constexpr uint32_t kSetPictureAt = 0x9C;  // (x, y)
constexpr uint32_t kPictureX = 0xAC;
constexpr uint32_t kPictureY = 0xB0;
constexpr uint32_t kWrapText = 0x184;  // (string, width), f1 -1, it frees the string
constexpr uint32_t kMakeString = 0x821E0E48;  // (string out, characters)

bool g_making_options = false;
int g_front_page = 0;  // the one open or last open there

int OptionSelected(uint32_t menu) { return int(R32(menu + kList + kTop) + R32(menu + kList + kLine)); }

void DescribePageRow(PPCContext& ctx, uint32_t menu) {
    int page = OptionSelected(menu) - kOptionsRows;
    CallSlot(ctx, R32(menu + kOptionName), kSetText, GuestText(GameWords(kPageNames[page])));
    static const uint32_t note = mem::AllocSystem(4);
    CallGuest(ctx, kMakeString, {note, GuestText(GameWords(kPageNotes[page]))});
    ctx.f[1] = -1;
    CallSlot(ctx, R32(menu + kOptionNote), kWrapText, note, kNoteWidth);
}

void SelectPageRow(PPCContext& ctx, uint32_t menu) {
    CallSlot(ctx, menu + kList, kListSelect, uint32_t(kOptionsRows + g_front_page));
    DescribePageRow(ctx, menu);
}

// onto one of the recomp's rows; the game's own step would look its name up past the end of a table
void StepOption(PPCContext& ctx, uint8_t* base, int step, uint32_t menu_step, uint32_t list_step, PPCFunc* own) {
    uint32_t menu = uint32_t(ctx.r[3]);
    uint32_t port = uint32_t(ctx.r[4]);
    int to = (OptionSelected(menu) + step + kHubRows) % kHubRows;
    if (to < kOptionsRows || R8(menu + kLocked)) return own(ctx, base);
    CallSlot(ctx, menu, menu_step, port);
    CallSlot(ctx, menu + kList, list_step, port);
    DescribePageRow(ctx, menu);
}

PanelRow FindRow(PPCContext& ctx, uint32_t panel, const char* text, const char* band, const char* line) {
    return {FindPanelText(ctx, panel, text), {FindPanelPicture(ctx, panel, band), FindPanelPicture(ctx, panel, line)}};
}

// the text and box under the rows, lower to make room for the seventh
void MoveDescription(PPCContext& ctx, uint32_t menu, double by) {
    for (uint32_t place : {kOptionName, kOptionNote}) {
        uint32_t text = R32(menu + place);
        ctx.f[1] = TextY(ctx, text) + by;
        CallSlot(ctx, text, kSetTextY);
    }
    uint32_t box = FindPanelPicture(ctx, R32(menu + kPanel), "bkg_detail_02");
    CallSlot(ctx, box, kPictureY);
    double y = ctx.f[1] + by;
    CallSlot(ctx, box, kPictureX);
    ctx.f[2] = y;
    CallSlot(ctx, box, kSetPictureAt);
}

}  // namespace

void cod3::OpenRecompPage(PPCContext& ctx, uint32_t pause_menu, int page) {
    // another player's in a split screen, there is one page
    if (g_own.menu && R32(g_own.menu) == PageVtable(g_own.vtable)) Close(ctx, g_own.menu);
    uint32_t system = R32(pause_menu + kSystem);
    CallSlot(ctx, system, kOpenMenu, kLevelOptions);
    uint32_t menu = R32(R32(system + kMenus) + kLevelOptions * 4);
    const Host& host = R32(menu + kSplit) ? kSplitLevel : kLevel;
    TakeMenu(ctx, menu, host);
    OpenPage(ctx, menu, host.layout, options::Page(page));
}

// (options menu, menu system): its constructor, then its list's, (list, lines, columns, rows, wraps)
PPC_FUNC(GUEST(Game_OptionsMenu)) {
    g_making_options = true;
    GUEST_ORIG(Game_OptionsMenu)(ctx, base);
    g_making_options = false;
}

PPC_FUNC(GUEST(Game_ListBox)) {
    if (g_making_options) ctx.r[4] = ctx.r[6] = kHubRows;
    GUEST_ORIG(Game_ListBox)(ctx, base);
}

// (options menu, panel): fills its rows and hides the fifth's pictures, which the panel has spare
PPC_FUNC(GUEST(Game_OptionsPanel)) {
    uint32_t menu = uint32_t(ctx.r[3]);
    uint32_t panel = uint32_t(ctx.r[4]);
    PanelRow fourth = FindRow(ctx, panel, "text_option_04", "bkg_row_04", "bkg_line_03");
    PanelRow rows[kPageRows] = {FindRow(ctx, panel, "text_option_05", "bkg_row_05", "bkg_line_04")};
    rows[1] = CopyRowBelow(ctx, panel, rows[0], fourth);
    rows[2] = CopyRowBelow(ctx, panel, rows[1], rows[0]);
    for (int i = 0; i < kPageRows; i++) {
        uint32_t cell = R32(R32(menu + kList + kLines) + uint32_t(kOptionsRows + i) * kLineBytes);
        W32(R32(cell + kCellTexts), rows[i].text);
        W32(cell + kCellKind, kTextCell);
    }
    ctx.r[3] = menu;
    ctx.r[4] = panel;
    GUEST_ORIG(Game_OptionsPanel)(ctx, base);
    for (uint32_t i = 0; i < kPageRows; i++) {
        uint32_t name = GuestText(GameWords(kPageNames[i]));
        CallGuest(ctx, SYM(Game_SetListRow), {menu + kList, kOptionsRows + i, 0, name});
    }
    for (uint32_t picture : rows[0].pictures) CallSlot(ctx, picture, kShow, 1);
    MoveDescription(ctx, menu, TextY(ctx, rows[0].text) - TextY(ctx, fourth.text));
}

// (options menu, menu before): opens on the row it was left on, the recomp's are unknown to it
PPC_FUNC(GUEST(Game_OptionsEnter)) {
    uint32_t menu = uint32_t(ctx.r[3]);
    uint32_t before = uint32_t(ctx.r[4]);
    if (OptionSelected(menu) >= kOptionsRows) CallSlot(ctx, menu + kList, kListSelect, 0);
    ctx.r[3] = menu;
    ctx.r[4] = before;
    GUEST_ORIG(Game_OptionsEnter)(ctx, base);
}

// (options menu, port)
PPC_FUNC(GUEST(Game_OptionsUp)) { StepOption(ctx, base, -1, kMenuUp, kListUp, GUEST_ORIG(Game_OptionsUp)); }

PPC_FUNC(GUEST(Game_OptionsDown)) { StepOption(ctx, base, 1, kMenuDown, kListDown, GUEST_ORIG(Game_OptionsDown)); }

// (options menu): A on the selected row
PPC_FUNC(GUEST(Game_OptionsPick)) {
    uint32_t options = uint32_t(ctx.r[3]);
    int page = OptionSelected(options) - kOptionsRows;
    if (page < 0) return GUEST_ORIG(Game_OptionsPick)(ctx, base);
    g_front_page = page;
    uint32_t system = R32(options + kSystem);
    CallSlot(ctx, system, kChangeMenu, kFrontControls);
    uint32_t menu = R32(R32(system + kMenus) + kFrontControls * 4);
    TakeMenu(ctx, menu, kFront);
    OpenPage(ctx, menu, kFront.layout, options::Page(page));
}
