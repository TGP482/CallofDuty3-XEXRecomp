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

constexpr uint32_t kFrameMs = kFrameCount + 4;

}  // namespace

// Level scripts that wait or count in frames, single player only

#if HAS_Game_WaitFrames
PPC_EXTERN_FUNC(__imp__sub_824A55E8);  // (seconds) the same wait by time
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
constexpr double kFrame = 1.0 / 60.0;
constexpr double kEarly = 0.002;  // frames are whole ms, so one may last 16
constexpr double kBehind = 0.05;  // a loop later than this has started again

bool CountsFrames(uint32_t script) {
    return std::find(std::begin(kCountingLoops), std::end(kCountingLoops), script) != std::end(kCountingLoops);
}

// seconds until a counting loop's next frame: a wait ends on a drawn frame, so what it runs over comes off the next one
double NextCount(uint32_t script) {
    static std::unordered_map<uint32_t, double> next_frames;  // in level seconds
    double now = kernel::R32(kLevelTime) * 0.001;
    double& next = next_frames[script];
    if (next < now - kBehind || next > now + kFrame / 2) next = now;
    next += kFrame;
    return next - now;
}

}  // namespace

// (frames): ends the script's turn. None or one is the next frame drawn, which scripts that move things need
PPC_FUNC(GUEST(Game_WaitFrames)) {
    int frames = int(ctx.r[3]);
    uint32_t script = kernel::R32(uint32_t(ctx.r[1]) + kReturnAddress);
    bool counts = CountsFrames(script);
    if (frames < 2 && !counts) return GUEST_ORIG(Game_WaitFrames)(ctx, base);
    ctx.f[1] = (counts ? NextCount(script) : frames * kFrame) - kEarly;
    __imp__sub_824A55E8(ctx, base);
}
#endif

// The player's footsteps, and the view and gun's bob

namespace {

constexpr uint32_t kMove = ByImage(0x829F1040, 0x82B922C8);  // the player's state first
constexpr uint32_t kMoveEnd = 0x20;  // ms

double g_bob_left = 0.0;  // the part of a count after the last move

}  // namespace

// before a move adds its ms, f13, at f0 counts each to the bob, f12. The game drops the part of a count left over, more
// of the time the shorter the frame, so each move adds its share of what the console's 17, 17 and 16 ms frames do
void KeepBobSpeed(PPCContext& ctx, uint8_t*) {
    int64_t counts = 2 * int64_t(ctx.f[0] * 17.0) + int64_t(ctx.f[0] * 16.0);  // in 50 ms
    int64_t end = kernel::R32(kernel::R32(kernel::R32(kMove)) + kMoveEnd);
    int64_t start = end - int64_t(ctx.f[13]);
    ctx.f[12] += double(counts * end / 50 - counts * start / 50);
    ctx.f[0] = 0.0;
    g_bob_left = double(counts * end % 50) / 50.0;
}

// the bob drawn, f12, with the part of a count so it moves evenly
void SmoothBob(PPCContext& ctx, uint8_t*) { ctx.f[12] += g_bob_left; }

// A dead player's slide

namespace {

constexpr uint32_t kMoveMs = ByImage(0x82A922D8, 0x82C748A8);

struct Slide {
    int start = 0;  // ms
    int end = 0;
};

// console frames begun this far into a slide, the first as it starts; a 60th in whole ms may last 17
int FramesBegun(int ms) { return (std::max(ms - 1, 0) * 60 + 999) / 1000; }

}  // namespace

// the speed a move takes off, f0: 20 as each console frame begins. Multiplayer runs a move again to predict it, so a
// slide is known by its time
void StepDeadSlide(PPCContext& ctx, uint8_t*) {
    static std::unordered_map<uint32_t, Slide> slides;  // by player state
    uint32_t player = kernel::R32(kernel::R32(kMove));
    Slide& slide = slides[player];
    int end = int(kernel::R32(player + kMoveEnd));
    int start = end - int(kernel::R32(kMoveMs));
    if (start < slide.start || start > slide.end) slide = {start, start};
    slide.end = std::max(slide.end, end);
    ctx.f[0] *= FramesBegun(end - slide.start) - FramesBegun(start - slide.start);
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
    Clock clock;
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
    AdvanceClock(int(kernel::R32(kFrameMs)), g_drawn->clock);
    if (kernel::R32(kShocked + client * 4)) {
        int extra = int(g_drawn->clock.due.size()) - 1;  // the game takes one itself
        uint32_t step = kFadeStep + client * 4;
        kernel::W32(step, kernel::R32(step) + extra);
        StoreFloat(kGrainTime, GF(kGrainTime) + extra * kGrainStep);
    }
    GUEST_ORIG(Game_ShockEffect)(ctx, base);
}

// (from, to): a random shake, asked for across then down, held between steps
PPC_FUNC(GUEST(Game_ShockShake)) {
    double& shake = g_drawn->shake[g_axis++];
    if (!g_drawn->clock.due.empty()) {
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

// Flickering lights

namespace {

constexpr uint32_t kRealMs = kFrameCount + ByImage(8, 4);  // the console flickers on in slow motion and pauses
constexpr double kConsoleFrame = 1000.0 / 60.0;

}  // namespace

// before a light may pick a new brightness: true keeps the last one, for all lights until a console frame has passed
bool HoldFlicker(PPCContext&, uint8_t*) {
    static uint32_t frame = 0;
    static double waiting = 0.0;
    static bool hold = true;
    uint32_t now = kernel::R32(kFrameCount);
    if (now == frame) return hold;
    frame = now;
    waiting = std::min(waiting + kernel::R32(kRealMs), 2.0 * kConsoleFrame);
    hold = waiting < kConsoleFrame - 2.0;  // frames are whole ms, so one may last 16
    if (!hold) waiting -= kConsoleFrame;
    return hold;
}

// Rain splashes

constexpr double kSplashes = 340.0;  // a second: 6, 6 and 5 in the console's 17, 17 and 16 ms frames

// how many land this frame, f0, of its seconds in f26. The game drops the part of one left over, kept here for the next
void KeepSplashes(PPCContext& ctx, uint8_t*) {
    static double left = 0.0;
    left += ctx.f[26] * kSplashes;
    ctx.f[0] = std::floor(left);
    left -= ctx.f[0];
}

// Multiplayer's countdown on a network error

// how many seconds it drops this frame, always a 60th on the console
void TimeNetworkCountdown(PPCContext& ctx, uint8_t*) { ctx.f[31] = kernel::R32(kFrameMs) * 0.001; }

// Slow motion's speed

// (ms): the frame's ms in slow motion, 0 while paused. The game drops the part of a ms left over, more of the time the
// shorter the frame, so it is kept for the next one
PPC_FUNC(GUEST(Game_ScaleMsec)) {
    static double left = 0.0;
    double exact = int32_t(ctx.r[3]) * double(Timescale());
    GUEST_ORIG(Game_ScaleMsec)(ctx, base);
    int msec = int32_t(ctx.r[3]);
    if (!msec) return;
    left = std::clamp(left + exact - msec, 0.0, 2.0);
    if (left < 1.0) return;
    left -= 1.0;
    ctx.r[3] = msec + 1;
}
