#include "common/dialog.h"

#include "common/menu_parts.h"
#include "common/play.h"
#include "cpu/dispatch.h"
#include "xdk/hle.h"

using kernel::CallGuest;
using kernel::R32;

namespace {

// dialogs, a menu system per client
constexpr uint32_t kDialogs = 0x82C6B2BC;
constexpr uint32_t kIsLarge = 0x60;  // its vtable slot, whether the second of its menus is shown
constexpr uint32_t kNoTitle = 0x820646D0;
constexpr uint32_t kYes = 0x8206E494;
constexpr uint32_t kNo = 0x8206E4A8;
constexpr uint32_t kNoAnswer = 1;

void JustClose(PPCContext& ctx, uint8_t*) { ctx.r[3] = 1; }

}  // namespace

void cod3::AskYesNo(PPCContext& ctx, uint32_t message, uint32_t yes) {
    static const uint32_t no = dispatch::HostThunk(JustClose);
    uint32_t dialogs = R32(kDialogs + ClientIndex() * 4);
    CallGuest(ctx, SYM(Game_OpenDialog), {dialogs, message, 0, 0, kNoTitle, 1});
    bool large = uint8_t(CallGuest(ctx, R32(R32(dialogs) + kIsLarge), {dialogs})) != 0;
    uint32_t menu = R32(R32(dialogs + cod3::kMenus) + large * 4);
    CallGuest(ctx, SYM(Game_AddAnswer), {menu, kYes, yes});
    CallGuest(ctx, SYM(Game_AddAnswer), {menu, kNo, no});
    CallGuest(ctx, SYM(Game_SelectAnswer), {dialogs, kNoAnswer});
    CallGuest(ctx, SYM(Game_ShowDialog), {dialogs, 1});
}
