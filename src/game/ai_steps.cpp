// Soldiers think in the shared steps of a 60th of a second whatever the frame rate, as their pathing breaks with short
// frames.
// A soldier moves by its animation, so every animation pass of the frame is run in its steps instead, by each
// step's time before its think, as at 60 fps. The level scripts and the game frame see where soldiers really are and
// how they stand; only after the frame are they and their bones put between their last two steps to be drawn.
#include <string_view>
#include <unordered_map>
#include <vector>

#include "common/think_steps.h"
#include "xdk/hle.h"

using namespace cod3;
using kernel::CallGuest;
using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(__imp__sub_823D6958);
PPC_EXTERN_FUNC(__imp__sub_823E8F60);
PPC_EXTERN_FUNC(__imp__sub_82406118);
PPC_EXTERN_FUNC(__imp__sub_82409FA8);
PPC_EXTERN_FUNC(__imp__sub_824BB6F8);
PPC_EXTERN_FUNC(__imp__sub_82500790);
PPC_EXTERN_FUNC(__imp__sub_825008A0);
PPC_EXTERN_FUNC(__imp__sub_82501608);
PPC_EXTERN_FUNC(__imp__sub_82501758);
PPC_EXTERN_FUNC(__imp__sub_82508FF8);
PPC_EXTERN_FUNC(__imp__sub_8251EB20);
PPC_EXTERN_FUNC(__imp__sub_8251EC28);
PPC_EXTERN_FUNC(__imp__sub_82522858);
PPC_EXTERN_FUNC(__imp__sub_82563FC0);
PPC_EXTERN_FUNC(__imp__sub_8256D3E0);

namespace {

constexpr uint32_t kRunSkeletonJobs = 0x824F38E8;  // () builds the bones of every queued skeleton
constexpr uint32_t kLinkEntity = 0x82513198;  // (entity)
constexpr uint32_t kSkeletonJobs = 0x82A2A228;  // count; the passes queue jobs, work through them at their end, clear it

// gentity
constexpr uint32_t kTrajectories = 0x14;  // position then angle trajectory, which the snapshot and the think read
constexpr uint32_t kTrajectoryWords = 19;
constexpr uint32_t kOldOrigin = 0x20;  // where the frame started, drawn from
constexpr uint32_t kNewOrigin = 0x2C;  // where it ended, drawn to
constexpr uint32_t kOldAngles = 0x48;
constexpr uint32_t kNewAngles = 0x54;  // the think's copy of kAngles
constexpr uint32_t kOrigin = 0x150;
constexpr uint32_t kAngles = 0x160;
constexpr uint32_t kRagdollRecord = 0x208;
constexpr uint32_t kActor = 0x214;
constexpr uint32_t kLinkedTo = 0x394;  // its link to a parent, which places it after the frame's thinks
constexpr uint32_t kFlags = 0x278;
constexpr uint32_t kScripted = 0x4000000;  // a script holds its think off, 8253C960
constexpr uint32_t kActorThink = 2;
constexpr uint8_t kCorpseType = 13;  // entity type byte at +0

// actor
constexpr uint32_t kActorMsec = 0x320;

// ragdoll record
constexpr uint32_t kLiveRagdoll = 0x568;  // 0 without one

// an animation pass the frame ran for a soldier, run in its steps instead
struct HeldAnim {
    PPCFunc* run;
    uint32_t r3;
    uint32_t r4;
};

// the entity as the game frame left it
struct RealState {
    uint32_t trajectories[kTrajectoryWords];
    Pose pose;
};

struct ActorSteps : Steps {
    std::vector<HeldAnim> anims;  // in the frame's order
    BoneSteps bones;
    Pose drawn{};    // shown last frame
    RealState real{};
    bool carried = false;  // what else moves it between steps stays, so it is drawn moved along
    uint32_t animated = 0;  // frame count its first due step's animation ran in the passes
    Pose stepped_from{};    // where that animation found it
    Pose stepped_to{};      // and left it
    size_t passed = 0;     // its bones' hash as the frame's passes left them
    bool posed = false;    // something else built its bones after the passes this frame (a scene still holding it)
    bool looks = false;    // its last step turned its head
    uint32_t ragdoll = 0;  // its ragdoll record, whose bone history follows its steps
    uint32_t thought = 0;  // frame count its think last ran
};

std::unordered_map<uint32_t, ActorSteps> g_actors;  // by entity, game thread only
ActorSteps* g_stepping = nullptr;
bool g_physics_history = false;  // in the physics step's pass over ragdoll records
bool g_animating = false;  // in the frame's animation passes
bool g_drawn = false;  // soldiers, vehicles and physics are where they were drawn, not where they are

Pose ActorPose(uint32_t entity) { return ReadPose(entity + kOrigin, entity + kAngles); }

void SetActorPose(uint32_t entity, const Pose& p) {
    WritePose(entity + kOrigin, entity + kAngles, p);
    for (uint32_t i = 0; i < 3; i++) StoreFloat(entity + kNewAngles + i * 4, p.angles[i]);
}

// a live ragdoll places the entity at its pelvis each physics step, with bones from there, while the soldier thinks on
// for half a second; its steps leave it where the ragdoll put it
bool Ragdolled(uint32_t entity) {
    uint32_t record = R32(entity + kRagdollRecord);
    return record && R32(record + kLiveRagdoll);
}

void SaveReal(uint32_t entity, RealState& real) {
    for (uint32_t i = 0; i < kTrajectoryWords; i++) real.trajectories[i] = R32(entity + kTrajectories + i * 4);
    real.pose = ActorPose(entity);
}

void LoadReal(uint32_t entity, const RealState& real) {
    for (uint32_t i = 0; i < kTrajectoryWords; i++) W32(entity + kTrajectories + i * 4, real.trajectories[i]);
    WritePose(entity + kOrigin, entity + kAngles, real.pose);
}

// how far apart two poses are, squared, angles the short way round
float Apart(const Pose& a, const Pose& b) {
    float sum = 0.0f;
    for (uint32_t i = 0; i < 3; i++) {
        float moved = b.origin[i] - a.origin[i];
        float turned = LerpAngle(a.angles[i], b.angles[i], 1.0f) - a.angles[i];
        sum += moved * moved + turned * turned;
    }
    return sum;
}

size_t BonesHash(uint32_t entity) {
    BoneSpan span = BonesOf(entity);
    return std::hash<std::string_view>{}({reinterpret_cast<const char*>(Host(span.at)), span.bytes});
}

// p moved as far as from moved to reach to
void MoveBy(Pose& p, const Pose& from, const Pose& to) {
    for (uint32_t i = 0; i < 3; i++) {
        p.origin[i] += to.origin[i] - from.origin[i];
        p.angles[i] += to.angles[i] - from.angles[i];
    }
}

// stepped this frame if its think ran last frame; one a script holds off animates in the frame's own order
ActorSteps* Stepped(uint32_t entity) {
    // a pass may run with no entity
    if (!entity || R32(entity + kThink) != kActorThink) return nullptr;
    if (R32(entity + kFlags) & kScripted) return nullptr;
    auto it = g_actors.find(entity);
    if (it == g_actors.end() || it->second.thought + 1 != R32(kFrameCount)) return nullptr;
    return &it->second;
}

// f1 seconds: one pass for one entity; a stepped soldier's waits for its steps
void HoldAnim(uint32_t entity, PPCFunc* run, PPCContext& ctx, uint8_t* base) {
    ActorSteps* s = g_animating ? Stepped(entity) : nullptr;
    if (!s) return run(ctx, base);
    s->anims.push_back({run, uint32_t(ctx.r[3]), uint32_t(ctx.r[4])});
}

// the passes the frame runs after its skeleton jobs, as they read the bones
bool ReadsBones(PPCFunc* run) {
    return run == __imp__sub_82500790 || run == __imp__sub_825008A0 || run == __imp__sub_8251EC28;
}

void RunAnim(const HeldAnim& a, int step, PPCContext& ctx, uint8_t* base) {
    ctx.r[3] = a.r3;
    ctx.r[4] = a.r4;
    ctx.f[1] = float(step) * 0.001f;
    a.run(ctx, base);
}

// in the frame's order: the passes that queue its skeleton, the skeleton jobs, the passes that read the bones
void RunAnims(const ActorSteps& s, int step, PPCContext& ctx, uint8_t* base) {
    if (s.anims.empty()) return;
    uint32_t waiting = R32(kSkeletonJobs);
    for (const HeldAnim& a : s.anims) {
        if (!ReadsBones(a.run)) RunAnim(a, step, ctx, base);
    }
    CallGuest(ctx, kRunSkeletonJobs, {});
    // its own jobs are done; any left by a think stay for the next frame's passes
    W32(kSkeletonJobs, waiting);
    for (const HeldAnim& a : s.anims) {
        if (ReadsBones(a.run)) RunAnim(a, step, ctx, base);
    }
}

// its animation steps on while the bones something else posed stay
void RunPosed(uint32_t entity, ActorSteps& s, int step, PPCContext& ctx, uint8_t* base) {
    BoneSpan span = BonesOf(entity);
    std::vector<uint8_t> bones(Host(span.at), Host(span.at) + span.bytes);
    RunAnims(s, step, ctx, base);
    KeepBones(entity, s.bones);
    if (BonesOf(entity).at == span.at) std::memcpy(Host(span.at), bones.data(), span.bytes);
}

// between its last two steps; a first step has nothing to blend from and is drawn as it is
void DrawBones(uint32_t entity, ActorSteps& s) {
    if (s.bones.before.size() != s.bones.after.size()) s.bones.before = s.bones.after;
    ShowBones(entity, s.bones, Between());
}

// a stepped soldier's turn in the passes: its first due step's animation, as the frame animates before its thinks,
// then its bones as drawn, which is what a scene posing it before the thinks blends from
void StepAnims(uint32_t entity, ActorSteps& s, PPCContext& ctx, uint8_t* base) {
    if (!g_clock.due.empty()) {
        int step = g_clock.due.front();
        StepTiming timing(step);
        s.stepped_from = ActorPose(entity);
        RunAnims(s, step, ctx, base);
        KeepBones(entity, s.bones);
        s.stepped_to = ActorPose(entity);
        s.animated = R32(kFrameCount);
    }
    if (!Ragdolled(entity)) DrawBones(entity, s);
    s.passed = BonesHash(entity);
}

// drawn between its last two steps, as the frame's snapshot takes it from here
void Show(uint32_t entity, ActorSteps& s, PPCContext& ctx, uint8_t* base) {
    float t = Between();
    SaveReal(entity, s.real);
    s.shown = Lerp(s.before, s.after, t);
    SetActorPose(entity, s.shown);
    WritePose(entity + kOldOrigin, entity + kOldAngles, s.drawn);
    WritePose(entity + kNewOrigin, entity + kNewAngles, s.shown);
    s.drawn = s.shown;
    CallGuest(ctx, kLinkEntity, {entity});
    // posed bones stay, as the console draws what the frame's last builder left
    if (!s.posed) DrawBones(entity, s);
}

// everything drawn between steps back where it really is, once per frame, before anything reads or moves it
void PutBack(PPCContext& ctx) {
    if (!g_drawn) return;
    g_drawn = false;
    DropFreed(g_actors);
    uint32_t frame = R32(kFrameCount);
    for (auto& [entity, s] : g_actors) {
        if (s.thought + 1 != frame || Ragdolled(entity)) continue;
        RestoreBones(entity, s.bones);
        // only where it was drawn and untouched since
        if (!SamePose(ActorPose(entity), s.shown)) continue;
        LoadReal(entity, s.real);
        CallGuest(ctx, kLinkEntity, {entity});
    }
    RestoreVehicles(ctx);
    RestorePhysics(ctx);
}

}  // namespace

// f1 seconds: the level scripts' turn, before the game frame; 0 while paused, when no script runs
PPC_FUNC(sub_824BB6F8) {
    double seconds = ctx.f[1];
    if (seconds != 0.0) PutBack(ctx);
    ctx.f[1] = seconds;
    __imp__sub_824BB6F8(ctx, base);
}

// (msec): the frame's animation passes, before its thinks
PPC_FUNC(sub_82563FC0) {
    g_animating = true;
    __imp__sub_82563FC0(ctx, base);
    g_animating = false;
    for (auto& [entity, s] : g_actors) {
        if (Stepped(entity) == &s && HandleOf(entity) == s.handle) StepAnims(entity, s, ctx, base);
    }
}

// its passes in order: (entity) the animation trees, the rest (task, entity): attached models, skeletons, the scripted
// move by the animation, and those of the other entity lists
PPC_FUNC(sub_82501608) { HoldAnim(uint32_t(ctx.r[4]), __imp__sub_82501608, ctx, base); }
PPC_FUNC(sub_82508FF8) { HoldAnim(uint32_t(ctx.r[3]), __imp__sub_82508FF8, ctx, base); }
PPC_FUNC(sub_82522858) { HoldAnim(uint32_t(ctx.r[4]), __imp__sub_82522858, ctx, base); }
// skeletons are still built each frame for what reads bones in it; the drawn ones come from the steps
PPC_FUNC(sub_82501758) {
    ActorSteps* s = g_animating ? Stepped(uint32_t(ctx.r[4])) : nullptr;
    if (s) s->anims.push_back({__imp__sub_82501758, uint32_t(ctx.r[3]), uint32_t(ctx.r[4])});
    __imp__sub_82501758(ctx, base);
}
PPC_FUNC(sub_8251EB20) { HoldAnim(uint32_t(ctx.r[4]), __imp__sub_8251EB20, ctx, base); }
PPC_FUNC(sub_82500790) { HoldAnim(uint32_t(ctx.r[4]), __imp__sub_82500790, ctx, base); }
PPC_FUNC(sub_825008A0) { HoldAnim(uint32_t(ctx.r[4]), __imp__sub_825008A0, ctx, base); }
PPC_FUNC(sub_8251EC28) { HoldAnim(uint32_t(ctx.r[4]), __imp__sub_8251EC28, ctx, base); }

// f1 seconds: each physics step, before the solver
PPC_FUNC(sub_82409FA8) {
    g_physics_history = true;
    __imp__sub_82409FA8(ctx, base);
    g_physics_history = false;
}

// (record) f1 seconds: shifts in the entity's bone places a new ragdoll takes its speed from; a stepped soldier
// moves only on its own steps, so its history is shifted there instead
PPC_FUNC(sub_82406118) {
    uint32_t record = uint32_t(ctx.r[3]);
    auto it = g_physics_history ? g_actors.find(R32(record)) : g_actors.end();
    bool stepped = it != g_actors.end() && it->second.thought == R32(kFrameCount);
    if (!stepped) return __imp__sub_82406118(ctx, base);
    it->second.ragdoll = record;
}

// (actor) f1 seconds: turns its head toward what it looks at
PPC_FUNC(sub_823D6958) {
    if (!g_stepping) return __imp__sub_823D6958(ctx, base);
    g_stepping->looks = true;
}

// (msec): the game frame, with soldiers and vehicles where they really are, then drawn between steps
PPC_FUNC(sub_8256D3E0) {
    int msec = int32_t(ctx.r[3]);
    PutBack(ctx);
    DropFreed(g_actors);
    AdvanceClock(msec);
    uint32_t frame = R32(kFrameCount);
    __imp__sub_8256D3E0(ctx, base);
    DropFreed(g_actors);
    for (auto it = g_actors.begin(); it != g_actors.end();) {
        ActorSteps& s = it->second;
        uint32_t entity = it->first;
        bool still_soldier = R32(entity + kThink) == kActorThink || kernel::R8(entity) == kCorpseType;
        if (s.thought == frame || s.anims.empty() || !still_soldier) {
            ++it;
            continue;
        }
        // held for a think that never came (killed), so it animates by the frame instead
        if (s.animated != frame) RunAnims(s, msec, ctx, base);
        RestoreBones(entity, s.bones);
        it = g_actors.erase(it);
    }
    for (auto& [entity, s] : g_actors) {
        bool placed_by_steps = R32(entity + kThink) == kActorThink && !Ragdolled(entity);
        if (s.thought == frame && placed_by_steps) Show(entity, s, ctx, base);
    }
    // step bones kept before physics draws its wheels, which RestorePhysics puts back after the vehicles' own
    KeepVehicleBones();
    ShowPhysics(ctx);
    ShowVehicles(ctx);
    ShowRiders(ctx);
    g_drawn = true;
}

// (entity, ms): a soldier's think, each frame
PPC_FUNC(sub_823E8F60) {
    uint32_t entity = uint32_t(ctx.r[3]);
    int msec = int32_t(ctx.r[4]);
    if (msec <= 0) return __imp__sub_823E8F60(ctx, base);
    if (R32(entity + kLinkedTo)) {
        // riding (a rowing boat): where it is comes from what it rides, so it thinks every frame as before
        auto it = g_actors.find(entity);
        if (it != g_actors.end()) {
            if (it->second.animated != R32(kFrameCount)) RunAnims(it->second, msec, ctx, base);
            RestoreBones(entity, it->second.bones);
            g_actors.erase(it);
        }
        ctx.r[3] = entity;
        ctx.r[4] = uint32_t(msec);
        return __imp__sub_823E8F60(ctx, base);
    }
    ActorSteps& s = g_actors[entity];
    Pose now = ActorPose(entity);
    uint32_t frame = R32(kFrameCount);
    if (s.thought + 1 != frame || s.handle != HandleOf(entity)) {
        // spawned, or its think was held off: starts where it stands
        s.before = s.after = s.shown = s.drawn = now;
        s.carried = false;
        s.posed = false;
        s.animated = 0;
        s.handle = HandleOf(entity);
        s.anims.clear();
        s.bones = {};
    } else {
        s.posed = BonesHash(entity) != s.passed;
        // the last step's bones for its think, not the drawn ones
        if (!s.posed) RestoreBones(entity, s.bones);
    }
    s.thought = frame;
    bool animated = s.animated == frame;
    // moved since the passes only by its own animation, which its first step starts before
    if (animated && SamePose(now, s.stepped_to)) now = s.stepped_from;
    // moved since its last step by something else (a hit, a script, a path it follows)
    Pose left = s.after;
    bool moved = !SamePose(now, left);
    if (moved && s.carried) {
        MoveBy(s.before, s.after, now);
        s.after = now;
    }
    bool first = true;
    for (int step : g_clock.due) {
        bool ran = first && animated;  // its animation ran in the passes
        s.before = ran ? now : ActorPose(entity);
        uint32_t actor = R32(entity + kActor);
        uint32_t frame_msec = R32(actor + kActorMsec);
        StepTiming timing(step);
        W32(actor + kActorMsec, uint32_t(step));
        if (!ran && s.posed) RunPosed(entity, s, step, ctx, base);
        if (!ran && !s.posed) {
            RunAnims(s, step, ctx, base);
            // kept before the think, as the frame builds them before its thinks
            KeepBones(entity, s.bones);
        }
        ctx.r[3] = entity;
        ctx.r[4] = uint32_t(step);
        s.looks = false;
        g_stepping = &s;
        __imp__sub_823E8F60(ctx, base);
        g_stepping = nullptr;
        W32(actor + kActorMsec, frame_msec);
        if (R32(entity + kThink) != kActorThink || !R32(entity + kActor)) {
            g_actors.erase(entity);
            return;
        }
        if (first && moved) {
            // a move its think undoes each step (a script holding its angles) is never drawn; one that stays is
            s.carried = Apart(ActorPose(entity), now) < Apart(ActorPose(entity), left);
            if (!s.carried) s.before = left;
        }
        first = false;
        if (s.ragdoll && R32(s.ragdoll) == entity) {
            ctx.r[3] = s.ragdoll;
            ctx.f[1] = step * 0.001;
            __imp__sub_82406118(ctx, base);
        }
    }
    if (g_clock.due.empty()) W32(entity + kNextThink, R32(kLevelTime) + 1);
    s.anims.clear();
    if (!g_clock.due.empty()) s.after = ActorPose(entity);
    if (s.looks) {
        // turned each frame from where it is drawn, then put back
        RealState real;
        SaveReal(entity, real);
        SetActorPose(entity, Lerp(s.before, s.after, Between()));
        ctx.r[3] = R32(entity + kActor);
        ctx.f[1] = msec * 0.001;
        __imp__sub_823D6958(ctx, base);
        LoadReal(entity, real);
    }
}
