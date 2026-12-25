// Things the game counts in drawn frames, over too soon at high frame rates. Here they last as long as at the
// console's 60 a second.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iterator>
#include <unordered_map>

#include "common/play.h"
#include "common/think_steps.h"

PPC_EXTERN_FUNC(GUEST_ORIG(Game_ScaleMsec));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_ShockEffect));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_ShockShake));

using namespace cod3;

namespace {

// real ms, as the console draws on in slow motion and pauses; multiplayer has neither and keeps no other
constexpr uint32_t kFrameMs = kFrameCount + ByImage(8, 4);
constexpr uint32_t kGameMs = kFrameCount + 4;  // slower in slow motion

}  // namespace

// Level scripts' waits. Each ends on a drawn frame, so the console's last up to a frame longer than asked

PPC_EXTERN_FUNC(GUEST_ORIG(Game_Wait));

namespace {

constexpr uint32_t kScript = ByImage(0x82A9097C, 0x82C72FCC);  // the one running
constexpr double kEarlyMs = 2.0;  // frames are whole ms, so one may last 16
constexpr float kLongWait = 60.0f;  // a frame more or less is nothing to these

// how many frames the console takes to count these seconds down to 0
int FramesIn(float seconds) {
    auto [longer, shorter] = ConsoleFrameMs();
    int frames = 0;
    while (seconds > 0.0f) seconds -= float(++frames % 3 ? longer : shorter) * 0.001f;
    return frames;
}

// ends the script's turn for this many console frames. What its last wait ran over comes off this one
void WaitConsoleFrames(PPCContext& ctx, uint8_t* base, int frames) {
    static std::unordered_map<uint32_t, double> ends;  // by script, in level ms
    double before = kernel::R32(kLevelTime);  // scripts run before the level's time moves on
    double now = before + kernel::R32(kGameMs);
    double& end = ends[kernel::R32(kScript)];
    if (end <= before || end > now + 2 * kEarlyMs) end = now;
    end += frames * ConsoleFrames::kMs * GameSpeed();
    ctx.f[1] = (end - now - kEarlyMs) * 0.001;
    GUEST_ORIG(Game_Wait)(ctx, base);
}

}  // namespace

// (seconds)
PPC_FUNC(GUEST(Game_Wait)) {
    float seconds = float(ctx.f[1]);
    if (seconds <= 0.0f || seconds > kLongWait) return GUEST_ORIG(Game_Wait)(ctx, base);
    WaitConsoleFrames(ctx, base, FramesIn(seconds));
}

// Level scripts that wait or count in frames, single player only

#if HAS_Game_WaitFrames
PPC_EXTERN_FUNC(GUEST_ORIG(Game_WaitFrames));

namespace {

// loops that count frames or move something a set amount in each, by where each goes on after its wait
constexpr uint32_t kCountingLoops[] = {
    0x89034BA8,  // island, 150 frames
    0x8905DA9C,  // stbert, gives up after 300
    0x8905F1FC,  // stbert, gives up after 300
    0x89054C80,  // saint_lo, every 140
    0x8903E6F8,  // saint_lo, as many as it is given
    0x890654FC,  // hostage, 20 tries
    0x8903C92C,  // blkbrn, view distance up 20
    0x8903CA44,  // and down
    0x8903183C,  // forest, view distance up 72
    0x890318A0,  // and down
    0x8903C77C,  // mace2, view distance up 200
    0x8903C7E0,  // and down
};
constexpr uint32_t kReturnAddress = 0x58;  // on the stack, saved by the level's wait function

bool CountsFrames(uint32_t script) {
    return std::find(std::begin(kCountingLoops), std::end(kCountingLoops), script) != std::end(kCountingLoops);
}

}  // namespace

// (frames): ends the script's turn. None or one is the next frame drawn, which scripts that move things need
PPC_FUNC(GUEST(Game_WaitFrames)) {
    int frames = int(ctx.r[3]);
    uint32_t script = kernel::R32(uint32_t(ctx.r[1]) + kReturnAddress);
    if (frames < 2 && !CountsFrames(script)) return GUEST_ORIG(Game_WaitFrames)(ctx, base);
    WaitConsoleFrames(ctx, base, std::max(frames, 1));
}
#endif

// The player's footsteps, and the view and gun's bob

namespace {

constexpr uint32_t kMove = ByImage(0x829F1040, 0x82B922C8);  // the player's state first
constexpr uint32_t kMoveEnd = 0x20;  // ms

double g_bob_left = 0.0;  // the part of a count after the last move

}  // namespace

// before a move adds its ms, f13, at f0 counts each to the bob, f12. The game drops the part of a count left over, more
// of the time the shorter the frame, so each move adds its share of what the console does
void KeepBobSpeed(PPCContext& ctx, uint8_t*) {
    double rate = CountedRate(ctx.f[0]);
    double end = kernel::R32(kernel::R32(kernel::R32(kMove)) + kMoveEnd);
    double start = end - ctx.f[13];
    ctx.f[12] += std::floor(end * rate) - std::floor(start * rate);
    ctx.f[0] = 0.0;
    g_bob_left = end * rate - std::floor(end * rate);
}

// the bob drawn, f12, with the part of a count so it moves evenly
void SmoothBob(PPCContext& ctx, uint8_t*) { ctx.f[12] += g_bob_left; }

// Moves that follow one another

namespace {

constexpr uint32_t kMoveMs = ByImage(0x82A922D8, 0x82C748A8);

// from the first one's start to the last one's end, in ms. Multiplayer runs moves again to predict them
struct Stretch {
    int start = 0;
    int end = 0;

    void Add(int from, int to) {
        if (from < start || from > end) *this = {from, from};
        end = std::max(end, to);
    }
};

struct Move {
    uint32_t player;
    int start;
    int end;
};

Move CurrentMove() {
    uint32_t player = kernel::R32(kernel::R32(kMove));
    int end = int(kernel::R32(player + kMoveEnd));
    return {player, end - int(kernel::R32(kMoveMs)), end};
}

}  // namespace

// Weapon timers. A shot drops what is left of the frame its timer runs out in, so shorter frames fired faster. Timers
// now go down by the console's whole frames

namespace {

// the ms a move takes off a timer. A timer at 0 takes none, so the next shot starts a new stretch
int TimerMs(uint32_t owner, int start, int end) {
    static std::unordered_map<uint32_t, Stretch> running;  // by player state or mounted gun
    Stretch& stretch = running[owner];
    stretch.Add(start, end);
    auto [longer, shorter] = ConsoleFrameMs();
    int three = 2 * longer + shorter;
    auto counted = [&](int time) {
        int frames = (time - stretch.start + 1) * 3 / three;  // one may end a ms early
        return (frames * three + 2) / 3;
    };
    return counted(end) - counted(start);
}

int WeaponMs() {
    auto [player, start, end] = CurrentMove();
    return TimerMs(player, start, end);
}

}  // namespace

// r10 off the time until the next shot, or off the shot's own delay
void CountWeaponTime(PPCContext& ctx, uint8_t*) { ctx.r[10] = WeaponMs(); }

// single player holds the delay while the trigger is held, r11 is what comes off next
void CountHeldDelay(PPCContext& ctx, uint8_t*) { ctx.r[11] = WeaponMs(); }

// r11 off a mounted gun's time until the next shot, r10, which goes on below 0. The gun is r31
void CountTurretTime(PPCContext& ctx, uint8_t*) {
    if (int16_t(ctx.r[10]) <= 0) return;
    int end = int(kernel::R32(kLevelTime));
    ctx.r[11] = TimerMs(uint32_t(ctx.r[31]), end - int(kernel::R32(kGameMs)), end);
}

// A dead player's slide

namespace {

// console frames begun this far into a slide, the first as it starts; a 60th in whole ms may last 17
int FramesBegun(int ms) {
    auto [longer, shorter] = ConsoleFrameMs();
    int three = 2 * longer + shorter;
    return (std::max(ms - 1, 0) * 3 + three - 1) / three;
}

}  // namespace

// the speed a move takes off, f0: 20 as each console frame begins
void StepDeadSlide(PPCContext& ctx, uint8_t*) {
    static std::unordered_map<uint32_t, Stretch> slides;  // by player state
    auto [player, start, end] = CurrentMove();
    Stretch& slide = slides[player];
    slide.Add(start, end);
    ctx.f[0] *= FramesBegun(end - slide.start) - FramesBegun(start - slide.start);
}

// The controller's aim assist, single player only

// how much of the way the view goes to a soldier in a move as the gun comes up, f0 for one of the console's
void ScaleAimSnap(PPCContext& ctx, uint8_t*) {
    struct Last {
        int end;
        double raised;
    };
    static std::unordered_map<uint32_t, Last> lasts;  // by player state
    auto [player, start, end] = CurrentMove();
    Last& last = lasts[player];
    double frames = (end - start) / (ConsoleFrames::kMs * GameSpeed());
    double raised = ctx.f[0];  // how far up the gun is
    // the console's move is longer, so the gun is further up at its end
    double ahead = last.end == start ? (raised - last.raised) * (1.0 / frames - 1.0) / 2.0 : 0.0;
    last = {end, raised};
    ctx.f[0] = 1.0 - std::pow(std::clamp(1.0 - raised - ahead, 0.0, 1.0), frames);
}

// Shellshock's fade, grain and shake

namespace {

// a word per client
constexpr uint32_t kShocked = ByImage(0x82A2AC00, 0x82BCC8E8);
constexpr uint32_t kFadeStep = ByImage(0x82A2AC04, 0x82BCC938);

constexpr uint32_t kGrainTime = ByImage(0x82912AF8, 0x82A8FA08);
constexpr float kGrainStep = 1.0f / 30.0f;
constexpr uint32_t kViewClient = 0x28;

struct Shock {
    ConsoleFrames frames;
    int passed = 0;
    double shake[2]{};  // across and down
};
Shock g_shocks[4];  // split screen
Shock* g_drawn = g_shocks;
int g_axis = 0;

}  // namespace

// (view): draws a client's screen effects
PPC_FUNC(GUEST(Game_ShockEffect)) {
    uint32_t view = uint32_t(ctx.r[3]);
    uint32_t client = kMultiplayer && view ? kernel::R32(view + kViewClient) : 0;
    g_drawn = &g_shocks[client];
    g_axis = 0;
    g_drawn->passed = g_drawn->frames.Pass(kernel::R32(kFrameMs));
    if (kernel::R32(kShocked + client * 4)) {
        int extra = g_drawn->passed - 1;  // the game takes one itself
        uint32_t step = kFadeStep + client * 4;
        kernel::W32(step, kernel::R32(step) + extra);
        StoreFloat(kGrainTime, GF(kGrainTime) + extra * kGrainStep);
    }
    GUEST_ORIG(Game_ShockEffect)(ctx, base);
}

// (from, to): a random shake, asked for across then down, held between console frames
PPC_FUNC(GUEST(Game_ShockShake)) {
    double& shake = g_drawn->shake[g_axis++];
    if (g_drawn->passed) {
        GUEST_ORIG(Game_ShockShake)(ctx, base);
        shake = ctx.f[1];
    }
    ctx.f[1] = shake;
}

// The blurred trail while hurt, the last picture drawn over the new one

namespace {

// seconds since this client's last blend; split screen draws one each
float SinceLastBlend() {
    using RealClock = std::chrono::steady_clock;
    static RealClock::time_point last[4];
    RealClock::time_point& before = last[ClientIndex() % std::size(last)];
    RealClock::time_point now = RealClock::now();
    float seconds = std::chrono::duration<float>(now - before).count();
    before = now;
    return seconds;
}

uint32_t ToByte(float v) { return uint32_t(std::lround(v * 255.0f)); }

}  // namespace

// before the last picture's colour is set: r4 its ARGB, always a grey, and r31 its share of the blend, the same alpha
void KeepTrailLength(PPCContext& ctx, uint8_t*) {
    float share = float(ctx.r[31] & 0xFF) / 255.0f;
    float grey = float(ctx.r[4] & 0xFF) / 255.0f;
    float frames = std::min(SinceLastBlend() * 60.0f, 1.0f);
    if (share == 0.0f) return;
    float left = std::pow(share * grey, frames);  // of the trail after this blend
    float still = (1.0f - share) / (1.0f - share * grey);  // how bright a still picture settles
    float new_share = 1.0f - still * (1.0f - left);
    uint32_t alpha = ToByte(new_share);
    ctx.r[31] = alpha;
    ctx.r[4] = alpha << 24 | ToByte(left / new_share) * 0x010101;
}

// Lens flares fading as something hides or shows them

// how much a flare fades this frame, a tenth on the console
void ScaleFlareFade(PPCContext& ctx, uint8_t*) { ctx.f[17] *= kernel::R32(kFrameMs) * 0.06; }

// The start of a battle action

namespace {

// how much of the way is left this long into one, in a straight line from console frame to console frame. Each takes
// off 1% a ms of the time so far
double ActionWayLeft(double ms) {
    auto [longer, shorter] = ConsoleFrameMs();
    double left = 1.0;
    int start = 0;
    for (int frame = 1;; frame++) {
        int end = start + (frame % 3 ? longer : shorter);
        double next = left * std::max(1.0 - end * 0.01, 0.0);
        if (ms <= end) return left + (next - left) * (ms - start) / (end - start);
        left = next;
        start = end;
    }
}

}  // namespace

// before the player at r31 moves the rate times the seconds so far of the way still left. More frames got there sooner
void EaseIntoAction(PPCContext& ctx, uint8_t*) {
    static std::unordered_map<uint32_t, double> lasts;
    double& rate = ctx.f[kMultiplayer ? 13 : 0];
    double seconds = ctx.f[kMultiplayer ? 0 : 12];
    double& last = lasts[uint32_t(ctx.r[31])];
    double ms = seconds * 1000.0;
    bool console_frame = kernel::R32(kFrameMs) >= 16;  // right as it is
    if (ms > 0.0 && !console_frame) rate = (1.0 - ActionWayLeft(ms) / ActionWayLeft(last)) / seconds;
    last = ms;
}

// A struggle with a soldier

// what his strength grows by each frame while he wins, f0 for one of the console's, in the frame's f29 seconds
void GrowStruggle(PPCContext& ctx, uint8_t*) { ctx.f[0] = std::pow(ctx.f[0], ctx.f[29] * 60.0); }

// how much of the way its rumble goes to its new strength each frame, f11 for one of the console's
void EaseStruggleRumble(PPCContext& ctx, uint8_t*) {
    ctx.f[11] = 1.0 - std::pow(1.0 - ctx.f[11], kernel::R32(kFrameMs) * 0.06);
}

// What the game picks or samples afresh every frame

// true until one of the console's frames has passed, the same for all that ask in a frame. Holds a light's brightness
// and what the view's focus is worked out from
bool HoldFrame(PPCContext&, uint8_t*) {
    static ConsoleFrames frames;
    static uint32_t frame = 0;
    static bool hold = true;
    uint32_t now = kernel::R32(kFrameCount);
    if (now != frame) hold = !frames.Pass(kernel::R32(kFrameMs));
    frame = now;
    return hold;
}

// when the view's focus moves next, f12 is 30 ms from now. The console gets to it every other frame
void TimeFocus(PPCContext& ctx, uint8_t*) {
    constexpr double kApart = 2.0 * ConsoleFrames::kMs;
    static double next = 0.0;
    double now = ctx.f[12] - 30.0;
    if (now > next + kApart) next = now;
    next += kApart;
    ctx.f[12] = next - kEarlyMs;
}

// r3 a random number for how far the view shakes, picked in turn for each axis
void HoldShake(PPCContext& ctx, uint8_t* base) {
    static uint64_t picks[3];
    static int axis = 0;
    if (!HoldFrame(ctx, base)) picks[axis] = ctx.r[3];
    ctx.r[3] = picks[axis];
    axis = (axis + 1) % 3;
}

// a mounted gun's barrel as it fires, two random angles at r4
void HoldBarrelShake(PPCContext& ctx, uint8_t* base) {
    static float angles[2];
    uint32_t at = uint32_t(ctx.r[4]);
    for (uint32_t i = 0; i < 2; i++) {
        if (!HoldFrame(ctx, base)) angles[i] = GF(at + i * 4);
        StoreFloat(at + i * 4, angles[i]);
    }
}

// The gamma screen's bar and sounds that start late, which move a set amount each frame

void ScaleGamma(PPCContext& ctx, uint8_t*) { ctx.f[0] *= kernel::R32(kFrameMs) * 0.06; }
void ScaleSoundDelay(PPCContext& ctx, uint8_t*) { ctx.f[28] *= kernel::R32(kFrameMs) * 0.06; }

// Rain splashes

constexpr double kSplashes = 0.36;  // a ms

// how many land this frame, f0, of its seconds in f26. The game drops the part of one left over, kept here for the next
void KeepSplashes(PPCContext& ctx, uint8_t*) {
    static double left = 0.0;
    left += ctx.f[26] * 1000.0 * CountedRate(kSplashes);
    ctx.f[0] = std::floor(left);
    left -= ctx.f[0];
}

// Multiplayer's countdown on a network error

// how many seconds it drops this frame, always a 60th on the console
void TimeNetworkCountdown(PPCContext& ctx, uint8_t*) { ctx.f[31] = kernel::R32(kFrameMs) * 0.001; }

// Slow motion's speed

// (ms): the frame's ms in slow motion, 0 while paused. The game drops the part of a ms left over, more of the time the
// shorter the frame, so frames add up to the console's speed instead
PPC_FUNC(GUEST(Game_ScaleMsec)) {
    static double left = 0.0;
    left += int32_t(ctx.r[3]) * GameSpeed();
    GUEST_ORIG(Game_ScaleMsec)(ctx, base);
    if (Timescale() == 1.0f || !int32_t(ctx.r[3])) {
        left = 0.0;
        return;
    }
    int msec = std::clamp(int(left), 1, kLongestFrameMs);  // the game's own limits
    left = std::clamp(left - msec, -1.0, 1.0);
    ctx.r[3] = msec;
}
