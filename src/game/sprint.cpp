// Sprint. Single player kept the movement and stripped the commands to stubs, so they press multiplayer's button again.
#include "common/settings.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(__imp__sub_82509BB8);

namespace {

constexpr uint32_t kSprintButton = 0x829C8E68 + 360;  // the kbuttons entry for button bit 2, as in multiplayer
constexpr uint32_t kKeyDown = 0x8250BB50;
constexpr uint32_t kKeyUp = 0x8250A110;
constexpr uint32_t kWantsAim = 0x82509E10;  // the aim toggle against the aim key, as the command takes it

// usercmd
constexpr uint32_t kCmdButtons = 0x04;
constexpr uint32_t kSprintBit = 1u << 2;

}  // namespace

// +sprint (key, time)
PPC_FUNC(sub_8250A030) {
    if (cod3::Get().sprint) kernel::CallGuest(ctx, kKeyDown, {kSprintButton, uint32_t(ctx.r[3]), uint32_t(ctx.r[4])});
}

// -sprint (key, time); always lets go, so turning it off mid sprint stops it
PPC_FUNC(sub_8250A028) {
    kernel::CallGuest(ctx, kKeyUp, {kSprintButton, uint32_t(ctx.r[3]), uint32_t(ctx.r[4])});
}

// (command): sets its buttons from the keys; aiming lets go of sprint.
PPC_FUNC(sub_82509BB8) {
    uint32_t cmd = uint32_t(ctx.r[3]);
    __imp__sub_82509BB8(ctx, base);
    if (!kernel::CallGuest(ctx, kWantsAim, {})) return;
    kernel::W32(cmd + kCmdButtons, kernel::R32(cmd + kCmdButtons) & ~kSprintBit);
}
