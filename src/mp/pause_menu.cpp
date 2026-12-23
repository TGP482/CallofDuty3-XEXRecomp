// Recomp Settings, Mouse and Keyboard and Extended Controls in multiplayer's pause menu, from Quit's row down as in
// single player's. Quit goes last.
#include "common/menu_parts.h"
#include "common/options_menu.h"
#include "common/panel_rows.h"
#include "common/translations.h"

using kernel::R32;
using kernel::W16;
using kernel::W32;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_PauseMenu));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_SplitMenu));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_PausePanel));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_PauseSplitPanel));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_PauseEnter));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_PausePick));

namespace {

using namespace cod3;

constexpr uint32_t kFirstPageRow = 5;  // the game's quit
constexpr uint32_t kPages = 3;
constexpr uint32_t kQuitRow = kFirstPageRow + kPages;

// pause menu, one panel for the whole screen and one for a part of it, each with its own rows
constexpr uint32_t kPanel = 0x48;
constexpr uint32_t kSplitPanel = 0x54;
constexpr uint32_t kRowsShown = 0x28;  // 16 bit, eight unless set; a menu with more rows scrolls
constexpr uint32_t kRowsOnPanel = 0x58;
constexpr uint32_t kRowsOnSplitPanel = 0x60;

constexpr uint32_t kAddRow = 0x10;    // a menu's vtable slot, (index, text, delete the text with the row)
constexpr uint32_t kRowAbove = 0x08;  // in a row, 16 bit
constexpr uint32_t kRowBelow = 0x0A;
constexpr uint32_t kRowText = 0x10;
constexpr uint32_t kSetRowText = 0x30;  // vtable slots, (name, or the text itself)
constexpr uint32_t kShow = 0x3C;
constexpr uint32_t kSetTextY = 0x9C;

// nine rows where a split screen's panel has room for eight
constexpr double kSplitTop = 80;
constexpr double kSplitStep = 17.5;

bool g_making = false;

// two rows on the texts the panel has spare, then one copied below them
void AddRows(PPCContext& ctx, uint32_t menu, uint32_t panel, uint32_t rows, const PanelRow& seventh,
             const PanelRow& eighth) {
    CallSlot(ctx, menu, kAddRow, kFirstPageRow + 1, seventh.text);
    CallSlot(ctx, menu, kAddRow, kFirstPageRow + 2, eighth.text);
    AddRowBelow(ctx, menu, panel, eighth, seventh, kQuitRow, "MPGAME_QUIT");
    for (uint32_t i = 0; i < kPages; i++)
        CallSlot(ctx, RowAt(menu, int(kFirstPageRow + i)), kSetRowText, GuestText(GameWords(kPageNames[i])));
    for (uint32_t i = kFirstPageRow; i <= kQuitRow; i++) W32(R32(menu + rows) + i * 4, RowAt(menu, int(i)));
    W16(RowAt(menu, 0) + kRowAbove, uint16_t(kQuitRow));
    W16(RowAt(menu, int(kQuitRow)) + kRowBelow, 0);
}

}  // namespace

// (pause menu, menu system): its constructor, then the one it is built on, (menu, menu system, rows)
PPC_FUNC(GUEST(Game_PauseMenu)) {
    uint32_t menu = uint32_t(ctx.r[3]);
    g_making = true;
    GUEST_ORIG(Game_PauseMenu)(ctx, base);
    g_making = false;
    W16(menu + kRowsShown, uint16_t(kQuitRow + 1));
}

PPC_FUNC(GUEST(Game_SplitMenu)) {
    if (g_making) ctx.r[5] = kQuitRow + 1;
    GUEST_ORIG(Game_SplitMenu)(ctx, base);
}

// (pause menu, panel): makes its rows
PPC_FUNC(GUEST(Game_PausePanel)) {
    uint32_t menu = uint32_t(ctx.r[3]);
    GUEST_ORIG(Game_PausePanel)(ctx, base);
    uint32_t panel = R32(menu + kPanel);
    PanelRow seventh{FindPanelText(ctx, panel, "slot_07_text_option"), {FindPanelPicture(ctx, panel, "bkg_line_06")}};
    PanelRow eighth{FindPanelText(ctx, panel, "slot_08_text_option"), {FindPanelPicture(ctx, panel, "bkg_line_07")}};
    AddRows(ctx, menu, panel, kRowsOnPanel, seventh, eighth);
}

PPC_FUNC(GUEST(Game_PauseSplitPanel)) {
    uint32_t menu = uint32_t(ctx.r[3]);
    GUEST_ORIG(Game_PauseSplitPanel)(ctx, base);
    uint32_t panel = R32(menu + kSplitPanel);
    AddRows(ctx, menu, panel, kRowsOnSplitPanel, {FindPanelText(ctx, panel, "text_option_07")},
            {FindPanelText(ctx, panel, "text_option_08")});
    for (uint32_t i = 0; i <= kQuitRow; i++) {
        ctx.f[1] = kSplitTop + i * kSplitStep;
        CallSlot(ctx, R32(RowAt(menu, int(i)) + kRowText), kSetTextY);
    }
}

// (pause menu, menu before): opens, and hides the line below its spare row
PPC_FUNC(GUEST(Game_PauseEnter)) {
    uint32_t menu = uint32_t(ctx.r[3]);
    GUEST_ORIG(Game_PauseEnter)(ctx, base);
    CallSlot(ctx, FindPanelPicture(ctx, R32(menu + kPanel), "bkg_line_07"), kShow, 1);
}

// (pause menu): A on the selected row
PPC_FUNC(GUEST(Game_PausePick)) {
    uint32_t menu = uint32_t(ctx.r[3]);
    uint32_t row = uint32_t(Selected(menu));
    if (row >= kFirstPageRow && row < kQuitRow) return OpenRecompPage(ctx, menu, int(row - kFirstPageRow));
    if (row == kQuitRow) W16(menu + kSelected, uint16_t(kFirstPageRow));
    GUEST_ORIG(Game_PausePick)(ctx, base);
    if (row == kQuitRow) W16(menu + kSelected, uint16_t(kQuitRow));
}
