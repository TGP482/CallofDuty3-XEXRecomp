// Vehicles think in the shared steps of a 60th of a second whatever the frame rate, as their driving breaks with short
// frames. The game frame sees them where they really are, as the vehicle's own push of what it overlaps runs every
// frame before its think. Only after the frame, once the physics moved them too, are they put between their last two
// poses to be drawn, their bones (wheels and suspension the think sets) between the last two step frames and their
// turrets between their last two aims, and put back before the next. What rides them, the player too, is put on them as
// drawn the same way.
#include <array>
#include <cstring>
#include <iterator>
#include <unordered_map>
#include <vector>

#include "common/play.h"
#include "common/think_steps.h"
#include "xdk/hle.h"

using namespace cod3;
using kernel::CallGuest;
using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(__imp__sub_8256B460);

namespace {

constexpr uint32_t kLinkEntity = 0x82513198;    // (entity)
constexpr uint32_t kPlaceVehicle = 0x82541DE8;  // (entity, origin, angles, velocity): moves it and what rides on it
constexpr uint32_t kAimBones = 0x8254F4E8;      // (entity): turret, barrel and wheel bones from the aim below
constexpr uint32_t kRandSeed = 0x825F2E94;      // kAimBones shakes a firing barrel with it
constexpr uint32_t kPlaceRider = 0x8254ED68;    // (entity): on its parent's tag, as the link pass does
constexpr uint32_t kPlaceDriver = 0x8254E1D0;   // (player): the same for the driver's seat
constexpr uint32_t kPlacePassenger = 0x8254D3C8;  // (player): the same, turning the view with the parent
constexpr uint32_t kInClientFrame = 0x82A2A0DC;   // set while the client frame runs the player's vehicle think
constexpr uint32_t kEntities = 0x82A35CD4;        // pointers, 0 where one was deleted
constexpr uint32_t kEntityCount = 0x82A45CD4;
constexpr uint32_t kVehicleDefs = 0x829B1950;  // pointers by vehicle def index

// gentity
constexpr uint32_t kTrajectories = 0x14;  // position then angle trajectory, which the snapshot and the push read
constexpr uint32_t kTrajectoryWords = 19;
constexpr uint32_t kOldOrigin = 0x20;  // drawn from
constexpr uint32_t kOldAngles = 0x48;
constexpr uint32_t kOrigin = 0x150;
constexpr uint32_t kAngles = 0x160;
constexpr uint32_t kClient = 0x210;
constexpr uint32_t kVehicle = 0x21C;
constexpr uint32_t kDriveMode = 0x26B;  // byte
constexpr uint8_t kPlayerDrives = 2;
constexpr uint32_t kLinkedTo = 0x394;  // link record, its parent entity first
constexpr uint32_t kVehicleThink = 24;

// client
constexpr uint32_t kViewOrigin = 0x0;
constexpr uint32_t kClientFlags = 0xD0;
constexpr uint32_t kInVehicle = 0x100000;
constexpr uint32_t kSeat = 0x4F4;  // 0 drives
constexpr uint32_t kNoclip = 0x5AC;
constexpr uint32_t kUfo = 0x5B0;

// vehicle def
constexpr uint32_t kDefPhysics = 0x20C;  // byte, set when the physics places it, not the think

// vehicle
constexpr uint32_t kVehicleOrigin = 0xC0;
constexpr uint32_t kVehicleAngles = 0xE0;
constexpr uint32_t kVehicleVelocity = 0x100;
constexpr uint32_t kDefIndex = 0x178;  // short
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

// all its bones as the game frame left them and as drawn
struct FrameBones {
    uint32_t at = 0;
    std::vector<uint8_t> real;
    std::vector<uint8_t> shown;
};

struct VehicleSteps : Steps {
    uint32_t vehicle = 0;
    uint32_t thought = 0;  // frame count its think last ran
    bool stepped = false;  // this frame
    FrameBones frame_bones;
    BoneSteps bones;  // as each frame with a step left them
    Aim aim_before{};
    Aim aim_after{};
    Treads treads_before{};
    Treads treads_after{};
    Treads treads_shown{};
    Pose drawn{};  // shown last frame
    RealState real{};
    bool shown_now = false;  // drawn between steps this frame
};

// something linked to a drawn vehicle, as the game frame left it
struct RiderSteps {
    RealState real{};
    Pose shown{};
    uint32_t handle = 0;
};

std::unordered_map<uint32_t, VehicleSteps> g_vehicles;  // by entity, game thread only
std::unordered_map<uint32_t, RiderSteps> g_riders;      // by entity, from one frame's show to the next's restore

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

// placed by its body as a physics object, which physics_steps.cpp draws between steps
bool Physical(uint32_t vehicle) {
    uint32_t def = R32(kVehicleDefs + uint32_t(int16_t(kernel::R16(vehicle + kDefIndex))) * 4);
    return kernel::R8(def + kDefPhysics) != 0;
}

// still the vehicle its steps are for
bool Current(uint32_t entity, const VehicleSteps& s) {
    return R32(entity + kThink) == kVehicleThink && R32(entity + kVehicle) == s.vehicle;
}

void SaveBones(uint32_t entity, FrameBones& f) {
    BoneSpan span = BonesOf(entity);
    f.at = span.at;
    f.real.assign(Host(span.at), Host(span.at) + span.bytes);
    f.shown.clear();
}

void NoteShownBones(uint32_t entity, FrameBones& f) {
    BoneSpan span = BonesOf(entity);
    if (span.at == f.at) f.shown.assign(Host(span.at), Host(span.at) + span.bytes);
}

// the frame's bones again, unless something built them since they were drawn
void LoadBones(uint32_t entity, const FrameBones& f) {
    BoneSpan span = BonesOf(entity);
    bool same = span.at == f.at && span.bytes == f.shown.size() && span.bytes == f.real.size();
    if (!span.bytes || !same) return;
    uint8_t* bones = Host(span.at);
    if (std::memcmp(bones, f.shown.data(), span.bytes) == 0) std::memcpy(bones, f.real.data(), span.bytes);
}


void Show(uint32_t entity, VehicleSteps& s, PPCContext& ctx) {
    SaveReal(entity, s.real);
    SaveBones(entity, s.frame_bones);
    float t = Between();
    s.shown = Lerp(s.before, s.after, t);
    if (!Physical(s.vehicle)) {
        SetVehiclePose(s.vehicle, s.shown);
        Place(ctx, entity, s.vehicle);
        SetVehiclePose(s.vehicle, s.after);
        WritePose(entity + kOldOrigin, entity + kOldAngles, s.drawn);
    }
    s.drawn = s.shown;
    ShowBones(entity, s.bones, t);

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
    NoteShownBones(entity, s.frame_bones);
}

// what rides on it back with it, then the entity exactly as the frame left it
void Restore(uint32_t entity, VehicleSteps& s, PPCContext& ctx) {
    LoadBones(entity, s.frame_bones);
    if (Physical(s.vehicle)) return;
    Place(ctx, entity, s.vehicle);
    LoadReal(entity, s.real);
    CallGuest(ctx, kLinkEntity, {entity});
}

void SetViewOrigin(uint32_t player, const float origin[3]) {
    uint32_t client = R32(player + kClient);
    for (uint32_t i = 0; i < 3; i++) StoreFloat(client + kViewOrigin + i * 4, origin[i]);
}

// the client frame's placing of the player, false where it leaves the player alone
bool PlacePlayer(PPCContext& ctx, uint32_t player) {
    uint32_t client = R32(player + kClient);
    if (R32(client + kNoclip) || R32(client + kUfo)) return false;
    bool driving = (R32(client + kClientFlags) & kInVehicle) && !R32(client + kSeat);
    if (driving) {
        CallGuest(ctx, kPlaceDriver, {player});
        return true;
    }
    CallGuest(ctx, kPlacePassenger, {player});
    SetViewOrigin(player, EntityPose(player).origin);
    return true;
}

// the passenger's view turned with the drawn vehicle turns back by itself in the next frame's placing
void RestoreRiders(PPCContext& ctx) {
    DropFreed(g_riders);
    for (auto& [entity, r] : g_riders) {
        if (!SamePose(EntityPose(entity), r.shown)) continue;
        LoadReal(entity, r.real);
        if (entity == Player()) SetViewOrigin(entity, r.real.pose.origin);
        CallGuest(ctx, kLinkEntity, {entity});
    }
    g_riders.clear();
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
        bool moved = !Physical(s.vehicle) && !SamePose(EntityPose(entity), s.drawn);
        if (moved || !SamePose(VehiclePose(s.vehicle), s.after)) continue;
        Restore(entity, s, ctx);
    }
    RestoreRiders(ctx);
}

// the skeleton pass builds them at rest on frames without a step
void KeepVehicleBones() {
    DropFreed(g_vehicles);
    uint32_t frame = R32(kFrameCount);
    for (auto& [entity, s] : g_vehicles) {
        if (s.thought == frame && s.stepped && Current(entity, s)) KeepBones(entity, s.bones);
    }
}

void ShowVehicles(PPCContext& ctx) {
    DropFreed(g_vehicles);
    uint32_t frame = R32(kFrameCount);
    for (auto& [entity, s] : g_vehicles) {
        s.shown_now = s.thought == frame && Current(entity, s);
        if (!s.shown_now) continue;
        if (s.stepped) s.after = VehiclePose(s.vehicle);
        Show(entity, s, ctx);
    }
}

// riders were put on the vehicle as it really is, by the link pass or the client frame
void ShowRiders(PPCContext& ctx) {
    uint32_t count = R32(kEntityCount);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t entity = R32(kEntities + i * 4);
        uint32_t link = entity ? R32(entity + kLinkedTo) : 0;
        auto parent = link ? g_vehicles.find(R32(link)) : g_vehicles.end();
        if (parent == g_vehicles.end() || !parent->second.shown_now) continue;
        RiderSteps r;
        r.handle = HandleOf(entity);
        SaveReal(entity, r.real);
        if (entity != Player()) {
            CallGuest(ctx, kPlaceRider, {entity});
        } else if (!PlacePlayer(ctx, entity)) {
            continue;
        }
        r.shown = EntityPose(entity);
        g_riders[entity] = r;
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
        s.bones = {};
        s.vehicle = vehicle;
        s.handle = HandleOf(entity);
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
