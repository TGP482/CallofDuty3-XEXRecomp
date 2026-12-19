// Vehicles think in steps of a 60th of a second whatever the frame rate, as their driving breaks with short frames.
// Between steps they are drawn between their last two poses, their turrets between their last two aims.
#include <array>
#include <iterator>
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
constexpr uint32_t kAimBones = 0x8254F4E8;      // (entity): turret, barrel and wheel bones from the aim below
constexpr uint32_t kRandSeed = 0x825F2E94;      // kAimBones shakes a firing barrel with it

// gentity
constexpr uint32_t kOrigin = 0x150;
constexpr uint32_t kAngles = 0x160;
constexpr uint32_t kVehicle = 0x21C;
constexpr uint32_t kVehicleThink = 24;

// vehicle
constexpr uint32_t kVehicleOrigin = 0xC0;
constexpr uint32_t kVehicleAngles = 0xE0;
constexpr uint32_t kVehicleVelocity = 0x100;
// the aim kAimBones draws: turret, barrel, gunner turret, gunner barrel, steering
constexpr uint32_t kAimAngles[] = {0x410, 0x414, 0x420, 0x424, 0x430};

using Aim = std::array<float, std::size(kAimAngles)>;

struct VehicleSteps : Steps {
    Aim aim_before{};
    Aim aim_after{};
};

std::unordered_map<uint32_t, VehicleSteps> g_vehicles;  // by entity, game thread only

Pose VehiclePose(uint32_t vehicle) { return ReadPose(vehicle + kVehicleOrigin, vehicle + kVehicleAngles); }

void SetVehiclePose(uint32_t vehicle, const Pose& p) {
    WritePose(vehicle + kVehicleOrigin, vehicle + kVehicleAngles, p);
}

void Place(PPCContext& ctx, uint32_t entity, uint32_t vehicle) {
    uint32_t origin = vehicle + kVehicleOrigin;
    CallGuest(ctx, kPlaceVehicle, {entity, origin, vehicle + kVehicleAngles, vehicle + kVehicleVelocity});
}

Aim ReadAim(uint32_t vehicle) {
    Aim aim;
    for (size_t i = 0; i < aim.size(); i++) aim[i] = GF(vehicle + kAimAngles[i]);
    return aim;
}

void WriteAim(uint32_t vehicle, const Aim& aim) {
    for (size_t i = 0; i < aim.size(); i++) StoreFloat(vehicle + kAimAngles[i], aim[i]);
}

}  // namespace

// (entity, ms): a vehicle's think, each frame
PPC_FUNC(sub_8256B460) {
    uint32_t entity = uint32_t(ctx.r[3]);
    int msec = int32_t(ctx.r[4]);
    uint32_t vehicle = R32(entity + kVehicle);
    if (msec <= 0 || !vehicle) return __imp__sub_8256B460(ctx, base);
    VehicleSteps& s = g_vehicles[entity];
    Pose now = VehiclePose(vehicle);
    if (!SamePose(now, s.after)) {
        // a script or a respawn put it somewhere else
        s.before = s.after = s.shown = now;
        s.aim_before = s.aim_after = ReadAim(vehicle);
    }
    // its steps start from the real pose, with what rides on it, as without drawing between
    Place(ctx, entity, vehicle);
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
        s.aim_before = s.aim_after;
        s.aim_after = ReadAim(vehicle);
    }
    if (!thought) W32(entity + kNextThink, R32(kLevelTime) + 1);
    s.after = VehiclePose(vehicle);
    // the place call keeps the entity's pose as where it came from: the last frame's drawn one, as for soldiers
    WritePose(entity + kOrigin, entity + kAngles, s.shown);
    float t = Between(s);
    s.shown = Lerp(s.before, s.after, t);
    // placed at the drawn pose, the vehicle keeps its real one for the next step
    SetVehiclePose(vehicle, s.shown);
    Place(ctx, entity, vehicle);
    SetVehiclePose(vehicle, s.after);

    Aim drawn;
    for (size_t i = 0; i < drawn.size(); i++) drawn[i] = LerpAngle(s.aim_before[i], s.aim_after[i], t);
    WriteAim(vehicle, drawn);
    uint32_t seed = R32(kRandSeed);
    CallGuest(ctx, kAimBones, {entity});
    W32(kRandSeed, seed);
    WriteAim(vehicle, s.aim_after);
}
