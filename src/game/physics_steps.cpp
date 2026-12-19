// The physics world takes the shared steps of a 60th of a second whatever the frame rate, as hinged gates and doors
// pushed by a tank and ragdolls behave differently in short frames. A ragdoll writes its bones only on steps while the
// corpse's animation is built into the same bones every frame, so after the game frame they, and every physics
// object, are put between their last two steps.
#include <cstring>
#include <unordered_map>

#include "common/think_steps.h"
#include "xdk/hle.h"

using namespace cod3;

PPC_EXTERN_FUNC(__imp__sub_824139B8);
PPC_EXTERN_FUNC(__imp__sub_8240DA08);
PPC_EXTERN_FUNC(__imp__sub_8240FEC8);

namespace {

constexpr uint32_t kPlaceObject = 0x82487F40;  // (entity): origin, angles and links from its matrix

// physics objects
constexpr uint32_t kObjects = 0x826645A0;
constexpr uint32_t kObjectCount = 0x826648C4;
constexpr uint32_t kObjectEntity = 0x44;

// gentity
constexpr uint32_t kFlags = 0x278;
constexpr uint32_t kUnplaced = 0x80000000;  // the physics leaves its matrix alone
constexpr uint32_t kMatrix = 0x170;  // 4x4, set from its body each step

struct RagdollSteps {
    BoneSteps bones;
    std::vector<uint8_t> posed;  // the frame's animated bones, which a ragdoll blends in from at first
    uint32_t frame = 0;          // frame count of its last step
    uint32_t step = 0;           // physics step it last moved on
    uint32_t handle = 0;
};

// a physics object's matrix at its last two steps and as drawn
struct ObjectSteps {
    uint8_t before[kMatrixBytes];
    uint8_t after[kMatrixBytes];
    uint8_t shown[kMatrixBytes];
    bool drawn = false;
    uint32_t step = 0;
    uint32_t handle = 0;
};

uint32_t g_step = 0;  // game thread only
std::unordered_map<uint32_t, RagdollSteps> g_ragdolls;  // by entity
std::unordered_map<uint32_t, ObjectSteps> g_objects;    // by entity

void PlaceObject(PPCContext& ctx, uint32_t entity, const uint8_t* matrix) {
    std::memcpy(Host(entity + kMatrix), matrix, kMatrixBytes);
    kernel::CallGuest(ctx, kPlaceObject, {entity});
}

}  // namespace

namespace cod3 {

void RestorePhysics(PPCContext& ctx) {
    DropFreed(g_ragdolls);
    DropFreed(g_objects);
    for (auto& [entity, r] : g_ragdolls) RestoreBones(entity, r.bones);
    for (auto& [entity, o] : g_objects) {
        bool untouched = o.drawn && std::memcmp(Host(entity + kMatrix), o.shown, kMatrixBytes) == 0;
        if (untouched) PlaceObject(ctx, entity, o.after);
        o.drawn = false;
    }
}

void ShowPhysics(PPCContext& ctx) {
    DropFreed(g_ragdolls);
    DropFreed(g_objects);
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
        ShowBones(it->first, it->second.bones, t);
        ++it;
    }
}

}  // namespace cod3

// (ragdoll, entity) f1 seconds: moves the bones to the ragdoll's bodies, blended in from the animation at first
PPC_FUNC(sub_8240DA08) {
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
    __imp__sub_8240DA08(ctx, base);
    KeepBones(entity, r.bones);
}

// f1 seconds: each physics step, objects take their place from their bodies
PPC_FUNC(sub_8240FEC8) {
    __imp__sub_8240FEC8(ctx, base);
    uint32_t count = kernel::R32(kObjectCount);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t entity = kernel::R32(kernel::R32(kObjects + i * 4) + kObjectEntity);
        if (kernel::R32(entity + kFlags) & kUnplaced) continue;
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
}

// f1 seconds: physics objects, constraints and ragdolls, once a game frame
PPC_FUNC(sub_824139B8) {
    for (int step : g_clock.due) {
        g_step++;
        StepTiming timing(step);
        ctx.f[1] = float(step) * 0.001f;
        __imp__sub_824139B8(ctx, base);
    }
}
