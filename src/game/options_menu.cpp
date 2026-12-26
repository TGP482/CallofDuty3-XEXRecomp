// Recomp Settings, Mouse and Keyboard and Extended Controls in the main menu's options menu, on the fifth row its
// panel has spare and two copied below it, and in the pause menu (pause_menu.cpp). They show on the game's controls
// page, or in a level its options page (options_page.cpp).
#include "common/options_menu.h"

#include <string>
#include <string_view>
#include <utility>

#include "common/menu_parts.h"
#include "common/options_page.h"
#include "common/panel_rows.h"
#include "common/translations.h"

using kernel::R32;
using kernel::R8;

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
using namespace cod3;

constexpr uint32_t kControlsPage = 4;  // menus of the front end
constexpr uint32_t kLevelOptions = 1;  // and of a level
constexpr uint32_t kChangeMenu = 0x10;  // its vtable slot, (menu, player)

// the options menu
constexpr uint32_t kOptionsRows = 4;  // the game's, the recomp's rows come after them, one a page
constexpr uint32_t kRecompRow = kOptionsRows;
constexpr uint32_t kPageRows = 3;
constexpr uint32_t kHubRows = kOptionsRows + kPageRows;
constexpr uint32_t kOptionsPanel = 0x3C;
constexpr uint32_t kOptionsSelected = 0x48;  // the text naming the selected row
constexpr uint32_t kOptionsInstructions = 0x50;

constexpr const char* kLevelBars[] = {"HSensProgbar1", "HSensProgbar2", "VSensProgBar1",
                                      "VSensProgbar2", "MusicVolProgbar", "MusicVolumeProgbar2",
                                      "bkg_detail_07"};  // the three bars' tracks
constexpr uint32_t kPanel = 0x38;

constexpr uint8_t kLeft = 0x10;  // buttons
constexpr uint8_t kRight = 0x20;

bool g_open = false;  // asked for, the page shows it as it opens
O::Page g_open_page = O::Page::Settings;  // the list it opens on

void SetText(PPCContext& ctx, uint32_t text, std::string_view characters) {
    CallSlot(ctx, text, kSetText, GuestText(characters));
}

void ChangeMenu(PPCContext& ctx, uint32_t from, uint32_t to) { CallSlot(ctx, R32(from + kSystem), kChangeMenu, to); }

// Options menu

// the panel has parts for five rows; the sixth and seventh copy the fifth's, a row lower each
void AddRecompRows(PPCContext& ctx, uint32_t menu) {
    uint32_t panel = R32(menu + kOptionsPanel);
    PanelRow fourth = FindPanelRow(ctx, panel, "text_option_04", "bkg_row_04", "bkg_line_03");
    PanelRow fifth = FindPanelRow(ctx, panel, "text_option_05", "bkg_row_05", "bkg_line_04");
    CallSlot(ctx, menu, kAddRow, kRecompRow, fifth.text, 0);
    CallSlot(ctx, RowAt(menu, kRecompRow), kSetRowText, GuestText(GameWords(kPageNames[0])));
    for (uint32_t picture : fifth.pictures) CallSlot(ctx, picture, kShow, 1);
    PanelRow sixth = AddRowBelow(ctx, menu, panel, fifth, fourth, kRecompRow + 1, GameWords(kPageNames[1]).c_str());
    AddRowBelow(ctx, menu, panel, sixth, fifth, kRecompRow + 2, GameWords(kPageNames[2]).c_str());
    // the text and box under the rows make room for the seventh
    double row = TextY(ctx, fifth.text) - TextY(ctx, fourth.text);
    LowerText(ctx, FindPanelText(ctx, panel, "text_option_selected"), row);
    LowerText(ctx, FindPanelText(ctx, panel, "text_option_instructions"), row);
    LowerPicture(ctx, FindPanelPicture(ctx, panel, "bkg_detail_02"), row);
}

void DescribeRecompRows(PPCContext& ctx, uint32_t menu) {
    uint32_t page = uint32_t(Selected(menu)) - kRecompRow;
    if (page >= kPageRows) return;
    SetText(ctx, R32(menu + kOptionsSelected), GameWords(kPageNames[page]));
    SetText(ctx, R32(menu + kOptionsInstructions), GameWords(kPageNotes[page]));
}

// back to the menu it was opened from, on its row
template <uint32_t kHome, uint32_t kHomeRow>
void Leave(PPCContext& ctx, uint32_t menu) {
    uint32_t system = R32(menu + kSystem);
    ClosePage(ctx, menu);
    ChangeMenu(ctx, menu, kHome);
    if (!std::exchange(g_open, false)) return;  // the options menu's own enter selected it
    CallSlot(ctx, R32(R32(system + kMenus) + kHome * 4), kSelect, kHomeRow + uint32_t(g_open_page), 1);
}

// the controls page of the options menu; the panel has no arrows for lines 0 to 3
constexpr PageLayout kFront{
    .panel = kPanel,
    .shown = 8,
    .values = 0x50,
    .value_text = 0x54,
    .arrows = 0x74,
    .arrow_pairs = 8,
    .arrow_line = 4,
    .help = 0x3C,
    .selected_text = 0x48,
    .instructions = 0x4C,
    .title = "text_title_main",
    .title_name = 0x8207009C,
    .label_names = 0x82064810,
    .bars = kFrontBars,
    .frame_bottom = 300,
    .slider = kFrontSlider,
    .leave = Leave<0xE, 4>,
};
// the pause menu's options, its last two lines are Reset and Back further down
constexpr PageLayout kLevel{
    .panel = kPanel,
    .shown = 9,
    .values = 0x3C,
    .value_text = 0x40,
    .arrows = 0x58,
    .arrow_pairs = 6,
    .help = 0x94,
    .title = "AdvancedOptions",
    .title_name = 0x8206FEA4,
    .label_names = 0x8206462C,
    .bars = kLevelBars,
    .frame_bottom = 365,
    .reset_line = 9,
    .slider = {"MusicVolProgbar", "bkg_detail_07", "MusicVolumeProgbar2"},
    .leave = Leave<0, 5>,
};

}  // namespace

void cod3::OpenRecompPage(PPCContext& ctx, uint32_t pause_menu, int page) {
    g_open = true;
    g_open_page = O::Page(page);
    ChangeMenu(ctx, pause_menu, kLevelOptions);
}

// (options menu, menu system): its constructor, given room for the recomp's rows
PPC_FUNC(sub_824DA8A8) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824DA8A8(ctx, base);
    MakeRoom(ctx, menu, kHubRows);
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

bool Taken(PPCContext& ctx) { return RecompValues(uint32_t(ctx.r[3])) != 0; }

// (page, menu before): opens, the recomp's if asked for
void Enter(PPCContext& ctx, uint8_t* base, const PageLayout& layout, PPCFunc* own) {
    uint32_t menu = uint32_t(ctx.r[3]);
    uint64_t before = ctx.r[4];
    if (Taken(ctx)) ClosePage(ctx, menu);  // left some other way
    ctx.r[3] = menu;
    ctx.r[4] = before;
    own(ctx, base);
    if (g_open) OpenPage(ctx, menu, layout, g_open_page);
}

// a held button's repeat: up and down move, left and right step any value
void Repeat(PPCContext& ctx, uint8_t* base, PPCFunc* own) {
    uint32_t menu = uint32_t(ctx.r[3]);
    uint8_t held = R8(menu + kHeld);
    if (!Taken(ctx) || (held != kLeft && held != kRight)) return own(ctx, base);
    StepPage(ctx, menu, held == kRight ? 1 : -1);
}

void Up(PPCContext& ctx, uint32_t menu) { MovePage(ctx, menu, -1); }
void Down(PPCContext& ctx, uint32_t menu) { MovePage(ctx, menu, 1); }
void Left(PPCContext& ctx, uint32_t menu) { StepPage(ctx, menu, -1); }
void Right(PPCContext& ctx, uint32_t menu) { StepPage(ctx, menu, 1); }

// ours while the page shows the recomp's, else the game's own
void Press(PPCContext& ctx, uint8_t* base, PPCFunc* own, void (*ours)(PPCContext& ctx, uint32_t menu)) {
    if (!Taken(ctx)) return own(ctx, base);
    ours(ctx, uint32_t(ctx.r[3]));
}

}  // namespace

PPC_FUNC(sub_824DB638) { Enter(ctx, base, kFront, __imp__sub_824DB638); }
PPC_FUNC(sub_824E6588) { Enter(ctx, base, kLevel, __imp__sub_824E6588); }

PPC_FUNC(sub_824C3D90) { Repeat(ctx, base, __imp__sub_824C3D90); }
PPC_FUNC(sub_824C4278) { Repeat(ctx, base, __imp__sub_824C4278); }

PPC_FUNC(sub_824C3C08) { Press(ctx, base, __imp__sub_824C3C08, Up); }
PPC_FUNC(sub_824C4218) { Press(ctx, base, __imp__sub_824C4218, Up); }

PPC_FUNC(sub_824C3A80) { Press(ctx, base, __imp__sub_824C3A80, Down); }
PPC_FUNC(sub_824C41B8) { Press(ctx, base, __imp__sub_824C41B8, Down); }

// (page, right): left or right
PPC_FUNC(sub_824CCD40) { Press(ctx, base, __imp__sub_824CCD40, uint8_t(ctx.r[4]) ? Right : Left); }
PPC_FUNC(sub_824DC1C0) { Press(ctx, base, __imp__sub_824DC1C0, uint8_t(ctx.r[4]) ? Right : Left); }

// (page, row): the row picked
PPC_FUNC(sub_824CCC10) { Press(ctx, base, __imp__sub_824CCC10, PickOnPage); }
PPC_FUNC(sub_824E6020) { Press(ctx, base, __imp__sub_824E6020, PickOnPage); }

PPC_FUNC(sub_824CCC68) { Press(ctx, base, __imp__sub_824CCC68, BackOnPage); }
PPC_FUNC(sub_824F07B0) { Press(ctx, base, __imp__sub_824F07B0, BackOnPage); }

// (page, f1 seconds): its frame
PPC_FUNC(sub_824CD1A0) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824CD1A0(ctx, base);
    if (RecompValues(menu)) UpdatePage(ctx, menu);
}

PPC_FUNC(sub_824EE128) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824EE128(ctx, base);
    if (RecompValues(menu)) UpdatePage(ctx, menu);
}
