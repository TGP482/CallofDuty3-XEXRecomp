// Vehicles think in steps of a 60th of a second whatever the frame rate, as their driving breaks with short frames.
// Between steps they are drawn between their last two poses.
#include <unordered_map>

#include "common/think_steps.h"
#include "xdk/hle.h"

using namespace cod3;
using kernel::CallGuest;
using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(__imp__sub_8256B460);

namespace {

constexpr uint32_t kPlaceVehicle = 0x82541DE8;  // (entity, origin, angles, velocity): moves it and what rides on it

// gentity
constexpr uint32_t kOrigin = 0x150;
constexpr uint32_t kAngles = 0x160;
constexpr uint32_t kVehicle = 0x21C;
constexpr uint32_t kVehicleThink = 24;

// vehicle
constexpr uint32_t kVehicleOrigin = 0xC0;
constexpr uint32_t kVehicleAngles = 0xE0;
constexpr uint32_t kVehicleVelocity = 0x100;

std::unordered_map<uint32_t, Steps> g_vehicles;  // by entity, game thread only

Pose VehiclePose(uint32_t vehicle) { return ReadPose(vehicle + kVehicleOrigin, vehicle + kVehicleAngles); }

void SetVehiclePose(uint32_t vehicle, const Pose& p) {
    WritePose(vehicle + kVehicleOrigin, vehicle + kVehicleAngles, p);
}

}  // namespace

// (entity, ms): a vehicle's think, each frame
PPC_FUNC(sub_8256B460) {
    uint32_t entity = uint32_t(ctx.r[3]);
    int msec = int32_t(ctx.r[4]);
    uint32_t vehicle = R32(entity + kVehicle);
    if (msec <= 0 || !vehicle) return __imp__sub_8256B460(ctx, base);
    Steps& s = g_vehicles[entity];
    Pose now = VehiclePose(vehicle);
    if (!SamePose(now, s.after)) s.before = s.after = s.shown = now;  // a script or a respawn put it somewhere else
    s.waiting_ms += msec;
    bool thought = false;
    while (s.waiting_ms >= NextStep(s)) {
        int step = TakeStep(s);
        s.before = VehiclePose(vehicle);
        StepTiming timing(step);
        ctx.r[3] = entity;
        ctx.r[4] = uint32_t(step);
        __imp__sub_8256B460(ctx, base);
        thought = true;
        if (R32(entity + kThink) != kVehicleThink || R32(entity + kVehicle) != vehicle) {
            g_vehicles.erase(entity);
            return;
        }
    }
    if (!thought) W32(entity + kNextThink, R32(kLevelTime) + 1);
    s.after = VehiclePose(vehicle);
    // the place call keeps the entity's pose as where it came from: the last frame's drawn one, as for soldiers
    WritePose(entity + kOrigin, entity + kAngles, s.shown);
    s.shown = Lerp(s.before, s.after, Between(s));
    // placed at the drawn pose, the vehicle keeps its real one for the next step
    SetVehiclePose(vehicle, s.shown);
    uint32_t origin = vehicle + kVehicleOrigin;
    CallGuest(ctx, kPlaceVehicle, {entity, origin, vehicle + kVehicleAngles, vehicle + kVehicleVelocity});
    SetVehiclePose(vehicle, s.after);
}
