// The vehicles read the controller past the game's commands, here the binds join it.
#include "common/keys.h"
#include "common/mouse.h"
#include "common/play.h"
#include "xdk/hle.h"

using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(__imp__sub_82467680);
PPC_EXTERN_FUNC(__imp__sub_82467710);
PPC_EXTERN_FUNC(__imp__sub_8243EAA0);
PPC_EXTERN_FUNC(__imp__sub_82522138);

namespace {

using namespace cod3;

constexpr int kFullStick = 127;
constexpr uint32_t kFullTrigger = 255;

enum Control : uint32_t { kGas, kReverse, kHandBrake, kAlignTurret, kFireCoax };

bool ControlHeld(uint32_t control) {
    switch (control) {
        case kGas: return keys::Held(keys::kForward);
        case kReverse: return keys::Held(keys::kBackpedal);
        case kHandBrake: return keys::Held(keys::kStandJump);
        case kAlignTurret: return keys::Held(keys::kToggleAim) || keys::Held(keys::kAim);
        case kFireCoax: return keys::Held(keys::kSmoke);
    }
    return false;
}

constexpr uint32_t kCameraIdle = 160;  // float seconds since the right stick moved

// the client's sticks after the dead zone, a row of right x, right y, left x, left y per player
constexpr uint32_t kSticks = 0x829C9140;
constexpr uint32_t kSticksRow = 0x48;
constexpr uint32_t kLeftX = 8;
constexpr uint32_t kPlayer = 0x82A2A1C8;

int SteeringKeys() { return keys::Held(keys::kMoveRight) - keys::Held(keys::kMoveLeft); }

}  // namespace

// (layout, port, steering, x out, y out): y is forward negative
PPC_FUNC(sub_82467680) {
    uint32_t x_out = uint32_t(ctx.r[6]);
    uint32_t y_out = uint32_t(ctx.r[7]);
    __imp__sub_82467680(ctx, base);
    NoteDriving();
    int x = SteeringKeys();
    int y = keys::Held(keys::kBackpedal) - keys::Held(keys::kForward);
    if (!x && !y) return;
    W32(x_out, uint32_t(x * kFullStick));
    W32(y_out, uint32_t(y * kFullStick));
}

// (layout, port, control): how far it is pressed
PPC_FUNC(sub_82467710) {
    uint32_t control = uint32_t(ctx.r[5]);
    __imp__sub_82467710(ctx, base);
    if (ControlHeld(control)) ctx.r[3] = kFullTrigger;
}

// (camera, player): swings back behind the vehicle once the right stick rests, the mouse keeps it out too
PPC_FUNC(sub_8243EAA0) {
    if (MouseMoved()) W32(uint32_t(ctx.r[3]) + kCameraIdle, 0);
    __imp__sub_8243EAA0(ctx, base);
}

// (): reads both sticks for the frame. The driver's hands pick their turn from the left one, not the steering
PPC_FUNC(sub_82522138) {
    __imp__sub_82522138(ctx, base);
    int x = SteeringKeys();
    if (!Driving() || !x) return;
    W32(kSticks + R32(kPlayer) * kSticksRow + kLeftX, uint32_t(x * kFullStick));
}
