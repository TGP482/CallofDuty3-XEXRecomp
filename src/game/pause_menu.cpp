// The pause menu's Select Storage Device row opens Recomp Settings, then Mouse and Keyboard on Quit's row and Extended
// Controls on one copied below it, as the options menu has them (options_menu.cpp). Quit moves to a row added last.
#include <string>

#include "common/menu_parts.h"
#include "common/options_menu.h"
#include "common/panel_rows.h"
#include "common/translations.h"

using kernel::R32;
using kernel::R8;

PPC_EXTERN_FUNC(__imp__sub_824CD768);
PPC_EXTERN_FUNC(__imp__sub_824DC9E0);
PPC_EXTERN_FUNC(__imp__sub_824E6640);
PPC_EXTERN_FUNC(__imp__sub_824F0B50);

namespace {

using cod3::CallSlot;
using cod3::GuestText;
using cod3::RowAt;

constexpr uint32_t kStorageRow = 5;  // the first page's, a row each after it
constexpr uint32_t kGameQuitRow = 6;
constexpr uint32_t kPages = 3;
constexpr uint32_t kQuitRow = kStorageRow + kPages;

// pause menu
constexpr uint32_t kPanel = 0x38;

// its vtable slots
constexpr uint32_t kPlaySound = 0x1C;
constexpr uint32_t kSelect = 0xA4;  // (row, sound)

// a row
constexpr uint32_t kDisabled = 0x16;     // a byte
constexpr uint32_t kSetDisabled = 0x20;  // vtable slots
constexpr uint32_t kSetText = 0x30;      // (name, or the text itself)

constexpr char kQuit[] = "PAUSEMENU_QUIT";
// the panel's last two rows, storage's and Quit's
constexpr const char* kAboveParts[] = {"text_option_01", "bkg_detail_10"};
constexpr const char* kLastParts[] = {"text_option_02", "bkg_detail_11"};

cod3::PanelRow FindRow(PPCContext& ctx, uint32_t panel, const char* const (&parts)[2]) {
    return {cod3::FindPanelText(ctx, panel, parts[0]), {cod3::FindPanelPicture(ctx, panel, parts[1]), 0}};
}

}  // namespace

// (pause menu, menu system): its constructor, given room for the recomp's rows
PPC_FUNC(sub_824DC9E0) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824DC9E0(ctx, base);
    cod3::MakeRoom(ctx, menu, int(kQuitRow) + 1);
}

// (pause menu, panel): makes its rows
PPC_FUNC(sub_824E6640) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824E6640(ctx, base);
    CallSlot(ctx, RowAt(menu, kStorageRow), kSetText, GuestText(cod3::GameWords(cod3::kPageNames[0])));
    CallSlot(ctx, RowAt(menu, kGameQuitRow), kSetText, GuestText(cod3::GameWords(cod3::kPageNames[1])));
    uint32_t panel = R32(menu + kPanel);
    cod3::PanelRow above = FindRow(ctx, panel, kAboveParts);
    cod3::PanelRow last = FindRow(ctx, panel, kLastParts);
    std::string extended_name = cod3::GameWords(cod3::kPageNames[2]);
    cod3::PanelRow extended = cod3::AddRowBelow(ctx, menu, panel, last, above, kStorageRow + 2, extended_name.c_str());
    cod3::AddRowBelow(ctx, menu, panel, extended, last, kQuitRow, kQuit);
}

// (pause menu): greys out what can't be picked now, the storage device among it
PPC_FUNC(sub_824CD768) {
    uint32_t row = RowAt(uint32_t(ctx.r[3]), kStorageRow);
    __imp__sub_824CD768(ctx, base);
    if (R8(row + kDisabled)) CallSlot(ctx, row, kSetDisabled, 0);
}

// (pause menu, up, row before): up from the top or down from the bottom wraps, the game's bottom was its row 6
PPC_FUNC(sub_824BD668) {
    uint32_t menu = uint32_t(ctx.r[3]);
    bool up = uint8_t(ctx.r[4]) != 0;
    uint32_t before = uint32_t(ctx.r[5]);
    uint32_t to = up ? kQuitRow : 0;
    if (before != (up ? 0 : kQuitRow)) return;
    CallSlot(ctx, menu, kSelect, to, 1);
    CallSlot(ctx, menu, kPlaySound);
}

// (pause menu, row): the row picked
PPC_FUNC(sub_824F0B50) {
    uint32_t row = uint32_t(ctx.r[4]);
    if (row == kQuitRow) ctx.r[4] = kGameQuitRow;
    if (row < kStorageRow || row >= kQuitRow) return __imp__sub_824F0B50(ctx, base);
    cod3::OpenRecompPage(ctx, uint32_t(ctx.r[3]), int(row - kStorageRow));
}
