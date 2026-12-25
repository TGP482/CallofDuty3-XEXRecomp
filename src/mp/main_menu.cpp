// The main menu without Xbox Live and Download Content, whose services are gone. System Link, Split Screen and Options
// move up a row each.
#include "common/menu_parts.h"
#include "common/panel_rows.h"

using kernel::CallGuest;
using kernel::R32;
using kernel::R8;
using kernel::W32;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_MainMenuPanel));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_MainMenuUp));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_MainMenuDown));

namespace {

using namespace cod3;

// the game's rows
constexpr uint32_t kLive = 0;
constexpr uint32_t kFirst = 1;
constexpr uint32_t kLast = 3;
constexpr uint32_t kDownload = 4;

// main menu
constexpr uint32_t kLocked = 0x30;  // a byte
constexpr uint32_t kList = 0x94;    // UIListBox, its rows
constexpr uint32_t kRow = 0x168;    // the selected one

// the list
constexpr uint32_t kLines = 0x04;
constexpr uint32_t kLineBytes = 0x10;
constexpr uint32_t kCellTexts = 0x0C;
constexpr uint32_t kSelectRow = 0x10;  // vtable slot

constexpr uint32_t kShow = 0x3C;  // a picture's vtable slot

// the bands and lines of the fourth and fifth rows
constexpr const char* kSparePictures[] = {"bkg_btn_back_04", "bkg_btn_back_05", "bkg_btn_line_03", "bkg_btn_line_04"};

uint32_t LineText(uint32_t menu, uint32_t line) {
    return R32(R32(R32(menu + kList + kLines) + line * kLineBytes) + kCellTexts);
}

void SelectRow(PPCContext& ctx, uint32_t menu, uint32_t row) {
    W32(menu + kRow, row);
    CallSlot(ctx, menu + kList, kSelectRow, row);
}

// from the last row shown the game's step starts at the hidden one past it, so it wraps with one sound
void Step(PPCContext& ctx, uint8_t* base, uint32_t edge, uint32_t past, PPCFunc* own) {
    uint32_t menu = uint32_t(ctx.r[3]);
    uint32_t port = uint32_t(ctx.r[4]);
    if (!R8(menu + kLocked) && R32(menu + kRow) == edge) SelectRow(ctx, menu, past);
    ctx.r[3] = menu;
    ctx.r[4] = port;
    own(ctx, base);
}

}  // namespace

// (main menu, panel): fills its rows
PPC_FUNC(GUEST(Game_MainMenuPanel)) {
    uint32_t menu = uint32_t(ctx.r[3]);
    uint32_t panel = uint32_t(ctx.r[4]);
    GUEST_ORIG(Game_MainMenuPanel)(ctx, base);
    // each row shown takes the text above its own, Xbox Live's gets the one left over
    uint32_t spare = R32(LineText(menu, kLast));
    for (uint32_t row = kLast; row >= kFirst; row--) W32(LineText(menu, row), R32(LineText(menu, row - 1)));
    W32(LineText(menu, kLive), spare);
    for (uint32_t row : {kLive, kDownload}) CallGuest(ctx, SYM(Game_SetListRow), {menu + kList, row, 0, GuestText("")});
    for (const char* name : kSparePictures) CallSlot(ctx, FindPanelPicture(ctx, panel, name), kShow, 0);
    SelectRow(ctx, menu, kFirst);
}

// (main menu, port)
PPC_FUNC(GUEST(Game_MainMenuUp)) { Step(ctx, base, kFirst, kDownload, GUEST_ORIG(Game_MainMenuUp)); }

PPC_FUNC(GUEST(Game_MainMenuDown)) { Step(ctx, base, kLast, kLive, GUEST_ORIG(Game_MainMenuDown)); }
