// Soldiers think in steps of a 60th of a second whatever the frame rate, as their pathing breaks with short frames.
// A soldier moves by its animation, so that is advanced on its steps too.
#include <cmath>
#include <unordered_map>

#include "common/think_steps.h"
#include "xdk/hle.h"

using namespace cod3;
using kernel::CallGuest;
using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(__imp__sub_823E8F60);
PPC_EXTERN_FUNC(__imp__sub_82501608);
PPC_EXTERN_FUNC(__imp__sub_82508FF8);

namespace {

constexpr uint32_t kFrameCount = 0x825F4E08;
constexpr uint32_t kLinkEntity = 0x82513198;  // (entity)

// gentity
constexpr uint32_t kOrigin = 0x150;
constexpr uint32_t kAngles = 0x160;
constexpr uint32_t kAnglesSent = 0x54;  // the think's copy of kAngles
constexpr uint32_t kActor = 0x214;
constexpr uint32_t kActorThink = 2;

// actor
constexpr uint32_t kActorMsec = 0x320;

// an animation update held back until the frame the think steps
struct HeldAnim {
    double seconds = 0;  // not yet advanced
    uint32_t frame = 0;
    bool now = false;  // advanced this frame
};

struct ActorSteps : Steps {
    HeldAnim trees;
    HeldAnim parts;
};

std::unordered_map<uint32_t, ActorSteps> g_actors;  // by entity, game thread only

Pose ActorPose(uint32_t entity) { return ReadPose(entity + kOrigin, entity + kAngles); }

void SetActorPose(uint32_t entity, const Pose& p) {
    WritePose(entity + kOrigin, entity + kAngles, p);
    for (uint32_t i = 0; i < 3; i++) StoreFloat(entity + kAnglesSent + i * 4, p.angles[i]);
}

// p moved as far as from moved to reach to
void MoveBy(Pose& p, const Pose& from, const Pose& to) {
    for (uint32_t i = 0; i < 3; i++) {
        p.origin[i] += to.origin[i] - from.origin[i];
        p.angles[i] += to.angles[i] - from.angles[i];
    }
}

ActorSteps* Stepped(uint32_t entity) {
    if (R32(entity + kThink) != kActorThink) return nullptr;
    auto it = g_actors.find(entity);
    return it == g_actors.end() ? nullptr : &it->second;
}

// runs an animation update in f1 seconds only on the frame the soldier's think steps, with the time held since
void HoldAnim(uint32_t entity, HeldAnim ActorSteps::*held, PPCFunc* update, PPCContext& ctx, uint8_t* base) {
    ActorSteps* s = Stepped(entity);
    if (!s) return update(ctx, base);
    HeldAnim& h = s->*held;
    uint32_t frame = R32(kFrameCount);
    if (h.frame != frame) {
        h.frame = frame;
        h.seconds += ctx.f[1];
        int msec = int(std::lround(ctx.f[1] * 1000));
        h.now = s->waiting_ms + msec >= NextStep(*s);
        if (!h.now) return;
        ctx.f[1] = h.seconds;
        h.seconds = 0;
    }
    if (h.now) update(ctx, base);
}

}  // namespace

// (entity) f1 seconds: advances its animation trees, before the thinks of the frame
PPC_FUNC(sub_82508FF8) { HoldAnim(uint32_t(ctx.r[3]), &ActorSteps::trees, __imp__sub_82508FF8, ctx, base); }

// (task, entity) f1 seconds: the same for what is attached to it
PPC_FUNC(sub_82501608) { HoldAnim(uint32_t(ctx.r[4]), &ActorSteps::parts, __imp__sub_82501608, ctx, base); }

// (entity, ms): a soldier's think, each frame
PPC_FUNC(sub_823E8F60) {
    uint32_t entity = uint32_t(ctx.r[3]);
    int msec = int32_t(ctx.r[4]);
    if (msec <= 0) return __imp__sub_823E8F60(ctx, base);
    ActorSteps& s = g_actors[entity];
    Pose now = ActorPose(entity);
    // drawn between steps, so put back where it really is, moved as much as anything else moved it since (a hit)
    MoveBy(s.before, s.shown, now);
    MoveBy(s.after, s.shown, now);
    SetActorPose(entity, s.after);
    s.waiting_ms += msec;
    bool thought = false;
    while (s.waiting_ms >= NextStep(s)) {
        int step = TakeStep(s);
        s.before = ActorPose(entity);
        uint32_t actor = R32(entity + kActor);
        uint32_t frame_msec = R32(actor + kActorMsec);
        StepTiming timing(step);
        W32(actor + kActorMsec, uint32_t(step));
        ctx.r[3] = entity;
        ctx.r[4] = uint32_t(step);
        __imp__sub_823E8F60(ctx, base);
        W32(actor + kActorMsec, frame_msec);
        thought = true;
        if (R32(entity + kThink) != kActorThink || !R32(entity + kActor)) {
            g_actors.erase(entity);
            return;
        }
    }
    if (!thought) W32(entity + kNextThink, R32(kLevelTime) + 1);
    s.after = ActorPose(entity);
    s.shown = Lerp(s.before, s.after, Between(s));
    SetActorPose(entity, s.shown);
    CallGuest(ctx, kLinkEntity, {entity});
}
