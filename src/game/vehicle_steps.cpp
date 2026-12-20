// Vehicles think in the shared steps of a 60th of a second whatever the frame rate, as their driving breaks with short
// frames. The game frame sees them where they really are, as the vehicle's own push of what it overlaps runs every
// frame before its think. Only after the frame, once the physics moved them too, are they put between their last two
// poses to be drawn, their turrets between their last two aims and their wheels between the physics' last two steps,
// and put back before the next.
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
PPC_EXTERN_FUNC(__imp__sub_824113F8);

namespace {

constexpr uint32_t kLinkEntity = 0x82513198;    // (entity)
constexpr uint32_t kPlaceVehicle = 0x82541DE8;  // (entity, origin, angles, velocity): moves it and what rides on it
constexpr uint32_t kAimBones = 0x8254F4E8;      // (entity): turret, barrel and wheel bones from the aim below
constexpr uint32_t kRandSeed = 0x825F2E94;      // kAimBones shakes a firing barrel with it
constexpr uint32_t kInClientFrame = 0x82A2A0DC;  // set while the client frame runs the player's vehicle think

// gentity
constexpr uint32_t kTrajectories = 0x14;  // position then angle trajectory, which the snapshot and the push read
constexpr uint32_t kTrajectoryWords = 19;
constexpr uint32_t kOldOrigin = 0x20;  // drawn from
constexpr uint32_t kOldAngles = 0x48;
constexpr uint32_t kOrigin = 0x150;
constexpr uint32_t kAngles = 0x160;
constexpr uint32_t kVehicle = 0x21C;
constexpr uint32_t kDriveMode = 0x26B;  // byte
constexpr uint8_t kPlayerDrives = 2;
constexpr uint32_t kVehicleThink = 24;

// physics vehicle
constexpr uint32_t kPhysicsEntity = 0x270;

// vehicle
constexpr uint32_t kVehicleOrigin = 0xC0;
constexpr uint32_t kVehicleAngles = 0xE0;
constexpr uint32_t kVehicleVelocity = 0x100;
// the aim kAimBones draws: turret, barrel, gunner turret, gunner barrel, steering
constexpr uint32_t kAimAngles[] = {0x410, 0x414, 0x420, 0x424, 0x430};

constexpr uint32_t kTreadScroll = 0x53C;  // left then right, how far the think rolled each track's texture

using Aim = std::array<float, std::size(kAimAngles)>;
using Treads = std::array<float, 2>;

// the entity as the game frame left it
struct RealState {
    uint32_t trajectories[kTrajectoryWords];
    Pose pose;
};

struct VehicleSteps : Steps {
    uint32_t vehicle = 0;
    uint32_t thought = 0;  // frame count its think last ran
    bool stepped = false;  // this frame
    BoneSteps bones;       // after each physics step
    Aim aim_before{};
    Aim aim_after{};
    Treads treads_before{};
    Treads treads_after{};
    Treads treads_shown{};
    Pose drawn{};  // shown last frame
    RealState real{};
};

std::unordered_map<uint32_t, VehicleSteps> g_vehicles;  // by entity, game thread only

Pose VehiclePose(uint32_t vehicle) { return ReadPose(vehicle + kVehicleOrigin, vehicle + kVehicleAngles); }

void SetVehiclePose(uint32_t vehicle, const Pose& p) {
    WritePose(vehicle + kVehicleOrigin, vehicle + kVehicleAngles, p);
}

Pose EntityPose(uint32_t entity) { return ReadPose(entity + kOrigin, entity + kAngles); }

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

Treads ReadTreads(uint32_t vehicle) { return {GF(vehicle + kTreadScroll), GF(vehicle + kTreadScroll + 4)}; }

void WriteTreads(uint32_t vehicle, const Treads& treads) {
    for (uint32_t i = 0; i < 2; i++) StoreFloat(vehicle + kTreadScroll + i * 4, treads[i]);
}

void SaveReal(uint32_t entity, RealState& real) {
    for (uint32_t i = 0; i < kTrajectoryWords; i++) real.trajectories[i] = R32(entity + kTrajectories + i * 4);
    real.pose = EntityPose(entity);
}

void LoadReal(uint32_t entity, const RealState& real) {
    for (uint32_t i = 0; i < kTrajectoryWords; i++) W32(entity + kTrajectories + i * 4, real.trajectories[i]);
    WritePose(entity + kOrigin, entity + kAngles, real.pose);
}

// still the vehicle its steps are for
bool Current(uint32_t entity, const VehicleSteps& s) {
    return R32(entity + kThink) == kVehicleThink && R32(entity + kVehicle) == s.vehicle;
}

void Show(uint32_t entity, VehicleSteps& s, PPCContext& ctx) {
    SaveReal(entity, s.real);
    float t = Between();
    s.shown = Lerp(s.before, s.after, t);
    SetVehiclePose(s.vehicle, s.shown);
    Place(ctx, entity, s.vehicle);
    SetVehiclePose(s.vehicle, s.after);
    WritePose(entity + kOldOrigin, entity + kOldAngles, s.drawn);
    s.drawn = s.shown;

    Aim drawn;
    for (size_t i = 0; i < drawn.size(); i++) drawn[i] = LerpAngle(s.aim_before[i], s.aim_after[i], t);
    WriteAim(s.vehicle, drawn);
    uint32_t seed = R32(kRandSeed);
    CallGuest(ctx, kAimBones, {entity});
    W32(kRandSeed, seed);
    WriteAim(s.vehicle, s.aim_after);
    // read when drawn, so it stays drawn until the next frame
    for (uint32_t i = 0; i < 2; i++) {
        float from = s.treads_before[i];
        s.treads_shown[i] = from + (s.treads_after[i] - from) * t;
    }
    WriteTreads(s.vehicle, s.treads_shown);
    ShowBones(entity, s.bones, t);
}

// what rides on it back with it, then the entity exactly as the frame left it
void Restore(uint32_t entity, VehicleSteps& s, PPCContext& ctx) {
    RestoreBones(entity, s.bones);
    Place(ctx, entity, s.vehicle);
    LoadReal(entity, s.real);
    CallGuest(ctx, kLinkEntity, {entity});
}

}  // namespace

namespace cod3 {

void RestoreVehicles(PPCContext& ctx) {
    DropFreed(g_vehicles);
    uint32_t frame = R32(kFrameCount);
    for (auto& [entity, s] : g_vehicles) {
        // only where it was drawn and untouched since
        if (s.thought + 1 != frame || !Current(entity, s)) continue;
        if (ReadTreads(s.vehicle) == s.treads_shown) WriteTreads(s.vehicle, s.treads_after);
        if (!SamePose(EntityPose(entity), s.drawn) || !SamePose(VehiclePose(s.vehicle), s.after)) continue;
        Restore(entity, s, ctx);
    }
}

void ShowVehicles(PPCContext& ctx) {
    DropFreed(g_vehicles);
    uint32_t frame = R32(kFrameCount);
    for (auto& [entity, s] : g_vehicles) {
        if (s.thought != frame || !Current(entity, s)) continue;
        if (s.stepped) s.after = VehiclePose(s.vehicle);
        Show(entity, s, ctx);
    }
}

}  // namespace cod3

// (entity, ms): a vehicle's think, each frame
PPC_FUNC(sub_8256B460) {
    uint32_t entity = uint32_t(ctx.r[3]);
    int msec = int32_t(ctx.r[4]);
    uint32_t vehicle = R32(entity + kVehicle);
    // the player's vehicle thinks in the client frame, its turn in the entity loop does nothing
    bool loop_turn = kernel::R8(entity + kDriveMode) == kPlayerDrives && !R32(kInClientFrame);
    if (msec <= 0 || !vehicle || loop_turn) return __imp__sub_8256B460(ctx, base);
    VehicleSteps& s = g_vehicles[entity];
    Pose now = VehiclePose(vehicle);
    uint32_t frame = R32(kFrameCount);
    bool spawned = s.thought + 1 != frame || s.vehicle != vehicle || s.handle != HandleOf(entity);
    if (spawned || !SamePose(now, s.after)) {
        // or a script, a respawn or its driver put it somewhere else
        s.before = s.after = s.shown = s.drawn = now;
        s.aim_before = s.aim_after = ReadAim(vehicle);
        s.treads_before = s.treads_after = s.treads_shown = ReadTreads(vehicle);
        s.vehicle = vehicle;
        s.handle = HandleOf(entity);
        s.bones = {};
    }
    s.thought = frame;
    s.stepped = !g_clock.due.empty();
    for (int step : g_clock.due) {
        s.before = VehiclePose(vehicle);
        StepTiming timing(step);
        ctx.r[3] = entity;
        ctx.r[4] = uint32_t(step);
        __imp__sub_8256B460(ctx, base);
        if (!Current(entity, s)) {
            g_vehicles.erase(entity);
            return;
        }
        s.aim_before = s.aim_after;
        s.aim_after = ReadAim(vehicle);
        s.treads_before = s.treads_after;
        s.treads_after = ReadTreads(vehicle);
    }
    // its pose after the frame's steps is taken once the physics moved it too
    if (!s.stepped) W32(entity + kNextThink, R32(kLevelTime) + 1);
}

// (physics vehicle) f1 seconds: each physics step, its wheel and suspension bones
PPC_FUNC(sub_824113F8) {
    uint32_t entity = R32(uint32_t(ctx.r[3]) + kPhysicsEntity);
    __imp__sub_824113F8(ctx, base);
    auto it = g_vehicles.find(entity);
    if (it != g_vehicles.end() && Current(entity, it->second)) KeepBones(entity, it->second.bones);
}
