// The physics world steps in 60ths of a second whatever the frame rate, as hinged gates and doors pushed by a tank
// and ragdolls behave differently in short frames. A ragdoll writes its bones only on steps while the corpse's
// animation is built into the same bones every frame, so after the game frame they are put between its last two steps.
#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "common/think_steps.h"
#include "xdk/hle.h"

using namespace cod3;

PPC_EXTERN_FUNC(__imp__sub_824139B8);
PPC_EXTERN_FUNC(__imp__sub_8240DA08);

namespace {

constexpr int kLongestFrameMs = 100;  // the physics never takes more than 0.1 s of a frame

struct RagdollSteps {
    BoneSteps bones;
    std::vector<uint8_t> posed;  // the frame's animated bones, which a ragdoll blends in from at first
    uint32_t frame = 0;          // frame count of its last step
    uint32_t step = 0;           // physics step it last moved on
};

Steps g_physics;  // game thread only
uint32_t g_step = 0;
std::unordered_map<uint32_t, RagdollSteps> g_ragdolls;  // by entity

}  // namespace

namespace cod3 {

void RestoreRagdolls() {
    for (auto& [entity, r] : g_ragdolls) RestoreBones(entity, r.bones);
}

void ShowRagdolls() {
    float t = Between(g_physics);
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

// f1 seconds: physics objects, constraints and ragdolls, once a game frame
PPC_FUNC(sub_824139B8) {
    int msec = int(std::lround(ctx.f[1] * 1000.0));
    g_physics.waiting_ms = std::min(g_physics.waiting_ms + msec, kLongestFrameMs);
    while (g_physics.waiting_ms >= NextStep(g_physics)) {
        int step = TakeStep(g_physics);
        g_step++;
        StepTiming timing(step);
        ctx.f[1] = float(step) * 0.001f;
        __imp__sub_824139B8(ctx, base);
    }
}
