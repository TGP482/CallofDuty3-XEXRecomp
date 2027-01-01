// Xbox Live's Quick Match hosts a match itself when nobody else does, for whoever presses it next to find.
#include <utility>

#include "common/menu_parts.h"
#include "core/log.h"
#include "xam/link.h"
#include "xam/xam.h"

using kernel::CallGuest;
using kernel::R32;
using kernel::R8;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_PickMatch));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_SearchDone));

namespace {

using namespace cod3;

constexpr uint32_t kFrontEnd = 0x82C6B218;  // the menu system
constexpr uint32_t kChangeMenu = 0x28;      // its vtable slot, (menu's number)
constexpr uint32_t kCreateMatch = 0;
constexpr uint32_t kPlayerMatch = 42;
constexpr uint32_t kQuickMatch = 0x4C;  // Player Match, a byte: its search is on
constexpr uint32_t kPressA = 0x90;      // a menu's vtable slot, (port)
constexpr uint32_t kFound = 0x82BCCADC;

bool g_host = false;  // nobody does, and it is our turn

uint32_t Menu(uint32_t number) { return R32(R32(R32(kFrontEnd) + kMenus) + number * 4); }

}  // namespace

// (): whether the search is over. One that finds nothing goes on until hosting is up to us
PPC_FUNC(GUEST(Game_SearchDone)) {
    GUEST_ORIG(Game_SearchDone)(ctx, base);
    g_host = false;
    bool quick = xam::OnLive() && R8(Menu(kPlayerMatch) + kQuickMatch);
    if (!uint8_t(ctx.r[3]) || !quick || R32(kFound)) return;
    g_host = xam::link::OursToHost();
    if (g_host) return;
    CallGuest(ctx, SYM(Game_SearchMatches), {});
    ctx.r[3] = 0;
}

// (player match menu): joins a match, or says there is none. Ours starts from Create Match as the player left it
PPC_FUNC(GUEST(Game_PickMatch)) {
    if (!std::exchange(g_host, false)) {
        GUEST_ORIG(Game_PickMatch)(ctx, base);
        return;
    }
    LOGR("quick match: nobody hosts, so we do");
    CallSlot(ctx, R32(kFrontEnd), kChangeMenu, kCreateMatch);
    CallSlot(ctx, Menu(kCreateMatch), kPressA);
}
