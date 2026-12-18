// Sprint. Single player kept the movement and stripped the commands to stubs, so they press multiplayer's button again.
#include "common/settings.h"
#include "xdk/hle.h"

namespace {

constexpr uint32_t kSprintButton = 0x829C8E68 + 360;  // the kbuttons entry for button bit 2, as in multiplayer
constexpr uint32_t kKeyDown = 0x8250BB50;
constexpr uint32_t kKeyUp = 0x8250A110;

}  // namespace

// +sprint (key, time)
PPC_FUNC(sub_8250A030) {
    if (cod3::Get().sprint) kernel::CallGuest(ctx, kKeyDown, {kSprintButton, uint32_t(ctx.r[3]), uint32_t(ctx.r[4])});
}

// -sprint (key, time); always lets go, so turning it off mid sprint stops it
PPC_FUNC(sub_8250A028) {
    kernel::CallGuest(ctx, kKeyUp, {kSprintButton, uint32_t(ctx.r[3]), uint32_t(ctx.r[4])});
}
