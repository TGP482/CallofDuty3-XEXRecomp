// The physics world takes the shared steps of a 60th of a second whatever the frame rate, as hinged gates and doors
// pushed by a tank and ragdolls behave differently in short frames. A ragdoll writes its bones only on steps while the
// corpse's animation is built into the same bones every frame, so after the game frame they, every physics object and
// the wheels of every physics vehicle are put between their last two steps.
#include <array>
#include <cstring>
#include <unordered_map>

#include "common/think_steps.h"
#include "xdk/hle.h"

using namespace cod3;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_PhysicsFrame));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_RagdollStep));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_PhysicsObjects));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_WheelStep));

namespace {

// (entity): origin, angles and links from its matrix

// physics objects
constexpr uint32_t kObjects = ByImage(0x826645A0, 0x82644F70);
constexpr uint32_t kObjectCount = ByImage(0x826648C4, 0x82645294);
constexpr uint32_t kObjectEntity = 0x44;

// gentity
constexpr uint32_t kFlags = ByImage(0x278, 0x26C);
constexpr uint32_t kUnplaced = 0x80000000;  // the physics leaves its matrix alone
constexpr uint32_t kMatrix = 0x170;  // 4x4, set from its body each step

// physics vehicle
constexpr uint32_t kWheelBones = 0x24;  // the bones each step writes, negative unused
constexpr uint32_t kPhysicsEntity = 0x270;
constexpr uint32_t kWheels = 8;

struct RagdollSteps {
    BoneSteps bones;
    std::vector<uint8_t> posed;  // the frame's animated bones, which a ragdoll blends in from at first
    uint32_t frame = 0;          // frame count of its last step
    uint32_t step = 0;           // physics step it last moved on
    uint32_t handle = 0;
};

// the matrix of a physics object, or of an entity its ragdoll carries, at its last two steps and as drawn
struct ObjectSteps {
    uint8_t before[kMatrixBytes];
    uint8_t after[kMatrixBytes];
    uint8_t shown[kMatrixBytes];
    bool drawn = false;
    uint32_t step = 0;
    uint32_t handle = 0;
};

// a physics vehicle's bones after its last two steps, of which only the wheels are its own
struct WheelSteps {
    BoneSteps bones;
    std::array<int32_t, kWheels> wheels{};
    uint32_t step = 0;
    uint32_t handle = 0;
};

uint32_t g_step = 0;  // game thread only
std::unordered_map<uint32_t, RagdollSteps> g_ragdolls;  // by entity
std::unordered_map<uint32_t, ObjectSteps> g_objects;    // by entity
std::unordered_map<uint32_t, WheelSteps> g_wheels;      // by entity

void PlaceObject(PPCContext& ctx, uint32_t entity, const uint8_t* matrix) {
    std::memcpy(Host(entity + kMatrix), matrix, kMatrixBytes);
    kernel::CallGuest(ctx, SYM(Game_PlaceObject), {entity});
}

// its matrix as the step left it
void KeepObject(uint32_t entity) {
    ObjectSteps& o = g_objects[entity];
    if (o.step + 1 == g_step && o.handle == HandleOf(entity)) {
        std::memcpy(o.before, o.after, kMatrixBytes);
    } else {
        std::memcpy(o.before, Host(entity + kMatrix), kMatrixBytes);
    }
    std::memcpy(o.after, Host(entity + kMatrix), kMatrixBytes);
    o.step = g_step;
    o.handle = HandleOf(entity);
}

// the wheel's offset in the bones, or past the end when unused
uint32_t WheelAt(int32_t bone) { return bone < 0 ? UINT32_MAX : uint32_t(bone) * kMatrixBytes; }

// only the wheels, the other bones are the frame's
void ShowWheels(uint32_t entity, WheelSteps& w, float t) {
    BoneSteps& b = w.bones;
    b.shown.clear();
    BoneSpan span = BonesOf(entity);
    bool kept = span.at == b.at && b.before.size() == span.bytes && b.after.size() == span.bytes;
    if (!span.bytes || !kept) return;
    uint8_t* out = Host(span.at);
    for (int32_t bone : w.wheels) {
        uint32_t at = WheelAt(bone);
        if (at < span.bytes) BlendMatrix(&b.before[at], &b.after[at], t, out + at);
    }
    b.shown.assign(out, out + span.bytes);
}

// the last step's wheels again, those still as drawn
void RestoreWheels(uint32_t entity, const WheelSteps& w) {
    const BoneSteps& b = w.bones;
    BoneSpan span = BonesOf(entity);
    if (span.at != b.at || b.shown.size() != span.bytes || b.after.size() != span.bytes) return;
    uint8_t* bones = Host(span.at);
    for (int32_t bone : w.wheels) {
        uint32_t at = WheelAt(bone);
        if (at >= span.bytes || std::memcmp(bones + at, &b.shown[at], kMatrixBytes) != 0) continue;
        std::memcpy(bones + at, &b.after[at], kMatrixBytes);
    }
}

}  // namespace

namespace cod3 {

void RestorePhysics(PPCContext& ctx) {
    DropFreed(g_ragdolls);
    DropFreed(g_objects);
    DropFreed(g_wheels);
    for (auto& [entity, r] : g_ragdolls) RestoreBones(entity, r.bones);
    for (auto& [entity, w] : g_wheels) RestoreWheels(entity, w);
    for (auto& [entity, o] : g_objects) {
        bool untouched = o.drawn && std::memcmp(Host(entity + kMatrix), o.shown, kMatrixBytes) == 0;
        if (untouched) PlaceObject(ctx, entity, o.after);
        o.drawn = false;
    }
}

void ShowPhysics(PPCContext& ctx) {
    DropFreed(g_ragdolls);
    DropFreed(g_objects);
    DropFreed(g_wheels);
    float t = Between();
    for (auto it = g_objects.begin(); it != g_objects.end();) {
        ObjectSteps& o = it->second;
        // asleep or gone
        if (o.step != g_step) {
            it = g_objects.erase(it);
            continue;
        }
        // at rest, already where it really is
        if (std::memcmp(o.before, o.after, kMatrixBytes) == 0) {
            ++it;
            continue;
        }
        BlendMatrix(o.before, o.after, t, o.shown);
        PlaceObject(ctx, it->first, o.shown);
        o.drawn = true;
        ++it;
    }
    for (auto it = g_ragdolls.begin(); it != g_ragdolls.end();) {
        // at rest or gone
        if (it->second.step != g_step) {
            it = g_ragdolls.erase(it);
            continue;
        }
        BoneSteps& bones = it->second.bones;
        // a first step has nothing to blend from, so its bones are drawn as they are, over the frame's animated ones
        if (bones.before.size() != bones.after.size()) bones.before = bones.after;
        ShowBones(it->first, bones, t);
        ++it;
    }
    for (auto it = g_wheels.begin(); it != g_wheels.end();) {
        // at rest or gone
        if (it->second.step != g_step) {
            it = g_wheels.erase(it);
            continue;
        }
        ShowWheels(it->first, it->second, t);
        ++it;
    }
}

}  // namespace cod3

// (ragdoll, entity) f1 seconds: the entity and its bones follow the ragdoll's bodies, blended in from the animation at
// first
PPC_FUNC(GUEST(Game_RagdollStep)) {
    uint32_t entity = uint32_t(ctx.r[4]);
    uint32_t frame = kernel::R32(kFrameCount);
    RagdollSteps& r = g_ragdolls[entity];
    if (r.handle != HandleOf(entity)) r = {};
    r.handle = HandleOf(entity);
    if (r.step + 1 != g_step) r.bones = {};
    BoneSpan span = BonesOf(entity);
    if (r.frame != frame) {
        r.posed.assign(Host(span.at), Host(span.at) + span.bytes);
    } else if (r.posed.size() == span.bytes) {
        // a second step in one frame blends from the same animation as the first
        std::memcpy(Host(span.at), r.posed.data(), span.bytes);
    }
    r.frame = frame;
    r.step = g_step;
    GUEST_ORIG(Game_RagdollStep)(ctx, base);
    KeepBones(entity, r.bones);
    // the step moved the entity to the ragdoll's pelvis, which the bones are measured from
    KeepObject(entity);
}

// f1 seconds: each physics step, objects take their place from their bodies
PPC_FUNC(GUEST(Game_PhysicsObjects)) {
    GUEST_ORIG(Game_PhysicsObjects)(ctx, base);
    uint32_t count = kernel::R32(kObjectCount);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t entity = kernel::R32(kernel::R32(kObjects + i * 4) + kObjectEntity);
        if (kernel::R32(entity + kFlags) & kUnplaced) continue;
        KeepObject(entity);
    }
}

// (physics vehicle) f1 seconds: each physics step, its wheel and suspension bones
PPC_FUNC(GUEST(Game_WheelStep)) {
    uint32_t physics = uint32_t(ctx.r[3]);
    uint32_t entity = kernel::R32(physics + kPhysicsEntity);
    GUEST_ORIG(Game_WheelStep)(ctx, base);
    WheelSteps& w = g_wheels[entity];
    if (w.handle != HandleOf(entity) || w.step + 1 != g_step) w = {};
    w.handle = HandleOf(entity);
    w.step = g_step;
    KeepBones(entity, w.bones);
    for (uint32_t i = 0; i < kWheels; i++) w.wheels[i] = int32_t(kernel::R32(physics + kWheelBones + i * 4));
}

// f1 seconds: physics objects, constraints and ragdolls, once a game frame
PPC_FUNC(GUEST(Game_PhysicsFrame)) {
    for (int step : g_clock.due) {
        g_step++;
        StepTiming timing(step);
        ctx.f[1] = float(step) * 0.001f;
        GUEST_ORIG(Game_PhysicsFrame)(ctx, base);
    }
}
