// The main menu without Download Content, whose store is gone.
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
constexpr uint32_t kFirst = 0;  // Xbox Live
constexpr uint32_t kLast = 3;   // Options
constexpr uint32_t kDownload = 4;

// main menu
constexpr uint32_t kList = 0x94;       // UIListBox, its rows
constexpr uint32_t kRow = 0x168;       // the selected one
constexpr uint32_t kSelectRow = 0x10;  // the list's vtable slot

// the fifth row's band and line
constexpr const char* kSparePictures[] = {"bkg_btn_back_05", "bkg_btn_line_04"};

void SelectRow(PPCContext& ctx, uint32_t menu, uint32_t row) {
    W32(menu + kRow, row);
    CallSlot(ctx, menu + kList, kSelectRow, row);
}

// from the first and last rows shown the game's step starts at the hidden one, so it wraps with one sound
void Step(PPCContext& ctx, uint8_t* base, uint32_t edge, PPCFunc* own) {
    uint32_t menu = uint32_t(ctx.r[3]);
    uint32_t port = uint32_t(ctx.r[4]);
    if (!R8(menu + kLocked) && R32(menu + kRow) == edge) SelectRow(ctx, menu, kDownload);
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
    CallGuest(ctx, SYM(Game_SetListRow), {menu + kList, kDownload, 0, GuestText("")});
    for (const char* name : kSparePictures) CallSlot(ctx, FindPanelPicture(ctx, panel, name), kShow, 0);
}

// (main menu, port)
PPC_FUNC(GUEST(Game_MainMenuUp)) { Step(ctx, base, kFirst, GUEST_ORIG(Game_MainMenuUp)); }

PPC_FUNC(GUEST(Game_MainMenuDown)) { Step(ctx, base, kLast, GUEST_ORIG(Game_MainMenuDown)); }
