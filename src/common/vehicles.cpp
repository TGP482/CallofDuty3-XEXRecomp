// The vehicles read the controller past the game's commands, here the binds join it.
#include "common/image.h"
#include "common/keys.h"
#include "common/mouse.h"
#include "common/play.h"
#include "xdk/hle.h"

using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_VehicleSteer));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_VehicleControl));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_VehicleCamera));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_ReadSticks));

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

constexpr uint32_t kCameraIdle = ByImage(160, 192);  // float seconds since the right stick moved

// the client's sticks after the dead zone, a row of right x, right y, left x, left y per player
constexpr uint32_t kSticks = ByImage(0x829C9140, 0x82B55310);
constexpr uint32_t kSticksRow = 0x48;
constexpr uint32_t kLeftX = 8;
constexpr uint32_t kPlayer = ByImage(0x82A2A1C8, 0x82BCBE9C);

int SteeringKeys() { return keys::Held(keys::kMoveRight) - keys::Held(keys::kMoveLeft); }

}  // namespace

// (layout, port, steering, x out, y out): y is forward negative
PPC_FUNC(GUEST(Game_VehicleSteer)) {
    uint32_t x_out = uint32_t(ctx.r[6]);
    uint32_t y_out = uint32_t(ctx.r[7]);
    GUEST_ORIG(Game_VehicleSteer)(ctx, base);
    NoteDriving();
    int x = SteeringKeys();
    int y = keys::Held(keys::kBackpedal) - keys::Held(keys::kForward);
    if (!x && !y) return;
    W32(x_out, uint32_t(x * kFullStick));
    W32(y_out, uint32_t(y * kFullStick));
}

// (layout, port, control): how far it is pressed
PPC_FUNC(GUEST(Game_VehicleControl)) {
    uint32_t control = uint32_t(ctx.r[5]);
    GUEST_ORIG(Game_VehicleControl)(ctx, base);
    if (ControlHeld(control)) ctx.r[3] = kFullTrigger;
}

// (camera, player): swings back behind the vehicle once the right stick rests, the mouse keeps it out too
PPC_FUNC(GUEST(Game_VehicleCamera)) {
    if (MouseMoved()) W32(uint32_t(ctx.r[3]) + kCameraIdle, 0);
    GUEST_ORIG(Game_VehicleCamera)(ctx, base);
}

// (): reads both sticks for the frame. The driver's hands pick their turn from the left one, not the steering
PPC_FUNC(GUEST(Game_ReadSticks)) {
    GUEST_ORIG(Game_ReadSticks)(ctx, base);
    int x = SteeringKeys();
    if (!Driving() || !x) return;
    W32(kSticks + R32(kPlayer) * kSticksRow + kLeftX, uint32_t(x * kFullStick));
}
