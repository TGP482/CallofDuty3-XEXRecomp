// What the game ties to the frame rate, kept as at the console's 60 a second. First what it counts or eases in drawn
// frames, then particles, physics and vehicles, which go by the console's steps (soldiers are in game/ai_steps.cpp)
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iterator>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "common/play.h"
#include "common/think_steps.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(GUEST_ORIG(Game_ScaleMsec));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_ShockEffect));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_ShockShake));

using namespace cod3;
using kernel::CallGuest;
using kernel::R32;
using kernel::W32;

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

// Hostage's courtyard checkpoint waits .1 s, then for its hostages to be in. They take a few drawn frames each, so at a
// high frame rate the last was in before it listened and the loading screen stayed up

#if HAS_Game_WaitEvent
PPC_EXTERN_FUNC(GUEST_ORIG(Game_DeliverEvent));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_WaitEvent));

namespace {

constexpr uint32_t kHostagesIn = 0x38BBA4FC;
constexpr uint32_t kEventName = 0x8;

bool g_hostages_in = false;
uint32_t g_event_time = 0;  // goes back when a level loads

}  // namespace

// (entity, event)
PPC_FUNC(GUEST(Game_DeliverEvent)) {
    uint32_t now = R32(kLevelTime);
    if (now < g_event_time) g_hostages_in = false;
    g_event_time = now;
    if (R32(uint32_t(ctx.r[4]) + kEventName) == kHostagesIn) g_hostages_in = true;
    GUEST_ORIG(Game_DeliverEvent)(ctx, base);
}

// (entity, zone, event): ends the script's turn
PPC_FUNC(GUEST(Game_WaitEvent)) {
    if (uint32_t(ctx.r[4]) == 0 && uint32_t(ctx.r[5]) == kHostagesIn && g_hostages_in) {
        ctx.r[3] = 1;
        return GUEST_ORIG(Game_WaitFrames)(ctx, base);
    }
    GUEST_ORIG(Game_WaitEvent)(ctx, base);
}
#endif

// The player's footsteps, and the view and gun's bob

namespace {

constexpr uint32_t kMove = ByImage(0x829F1040, 0x82B922C8);  // the player's state first
constexpr uint32_t kMoveEnd = 0x20;  // ms

std::unordered_map<uint32_t, double> g_bob_left;  // the part of a count after the last move, by player state

}  // namespace

// before a move adds its ms, f13, at f0 counts each to the bob, f12. The game drops the part of a count left over, more
// of the time the shorter the frame, so each move adds its share of what the console does
void KeepBobSpeed(PPCContext& ctx, uint8_t*) {
    double rate = CountedRate(ctx.f[0]);
    uint32_t player = kernel::R32(kernel::R32(kMove));
    double end = kernel::R32(player + kMoveEnd);
    double start = end - ctx.f[13];
    ctx.f[12] += std::floor(end * rate) - std::floor(start * rate);
    ctx.f[0] = 0.0;
    g_bob_left[player] = end * rate - std::floor(end * rate);
}

// the bob drawn, f12, of the player state at r11, with the part of a count so it moves evenly
void SmoothBob(PPCContext& ctx, uint8_t*) { ctx.f[12] += g_bob_left[uint32_t(ctx.r[11])]; }

// Moves that follow one another

namespace {

constexpr uint32_t kMoveMs = ByImage(0x82A922D8, 0x82C748A8);

// from the first one's start to the last one's end, in ms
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

// The player's movement. Short moves catch on the edges of small things and gain speed differently, so the player moves
// in the console's steps. Each frame also tries a move for the time since the last step, draws the player where that
// got to and undoes it. Aim, stance and weapons still run every frame

PPC_EXTERN_FUNC(GUEST_ORIG(Game_AirMove));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_LadderMove));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_Pmove));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_WalkMove));

namespace {

using Point = std::array<float, 3>;

constexpr uint32_t kPmoveTime = 0x4;  // its command's, after its player
constexpr uint32_t kPmoveBytes = 0x150;

// what a pmove works out for itself
constexpr uint32_t kLocals = ByImage(0x82A922B0, 0x82C74880);
constexpr uint32_t kLocalsBytes = 0xC0;
constexpr uint32_t kViewAxesBytes = 0x24;  // first in them
constexpr uint32_t kMoveSeconds = kLocals + 0x24;
constexpr uint32_t kOnGround = kLocals + 0x2C;

// player state, its place first
constexpr uint32_t kPlayerBytes = ByImage(0x540, 0x5DC);
constexpr uint32_t kSpeed = 0x10;
constexpr uint32_t kMoveType = 0x24;
constexpr uint32_t kDead = ByImage(4, 6);
constexpr uint32_t kPlayerFlags = 0x2C;
constexpr uint32_t kOnLadder = 0x10;
constexpr uint32_t kEventCount = ByImage(0xD4, 0xF4);
constexpr uint32_t kEvents = kEventCount + 4;  // the last four
constexpr uint32_t kEventValues = kEvents + 0x10;
constexpr uint32_t kSteppedUp = 0xA8;  // its value is the height + 128

constexpr float kFarthestPush = 32.0f;  // a mover's, anything longer is a teleport

struct Walk {
    Clock clock;
    bool placed = false;  // by its last pmove, not by something else
    Point at{};           // its last step
    Point shown{};
    Point speed{};        // as its last step left it, before an ally or a wall took it
    bool walked = false;  // this pmove moved it
    bool moving = false;
    uint8_t view_axes[kViewAxesBytes]{};  // this pmove's
};
std::unordered_map<uint32_t, Walk> g_walks;  // by player state
Walk* g_walk = nullptr;                      // the one in a pmove

float StepSeconds() {
    int ms = 0;
    for (int step : g_walk->clock.due) ms += step;
    return float(ms) * 0.001f;
}

Point ReadPoint(uint32_t at) { return {GF(at), GF(at + 4), GF(at + 8)}; }

void WritePoint(uint32_t at, const Point& p) {
    for (uint32_t i = 0; i < 3; i++) StoreFloat(at + i * 4, p[i]);
}

// how far steps in the ground raised the player since that event; the view smooths these itself
float SteppedUp(uint32_t player, uint32_t event) {
    int height = 0;
    for (; event != R32(player + kEventCount); event++) {
        uint32_t slot = (event & 3) * 4;
        if (R32(player + kEvents + slot) == kSteppedUp) height += int(R32(player + kEventValues + slot)) - 128;
    }
    return float(height);
}

// (what a move is given): walks, falls or climbs, whichever the player does by now
void MoveOn(uint32_t arg, float seconds, PPCContext& ctx, uint8_t* base) {
    std::memcpy(Host(kLocals), g_walk->view_axes, kViewAxesBytes);  // the move before it flattened them
    StoreFloat(kMoveSeconds, seconds);
    uint32_t player = R32(R32(kMove));
    CallGuest(ctx, SYM(Game_FindGround), {});
    if (R32(player + kMoveType) == kDead) CallGuest(ctx, SYM(Game_SlideDead), {});
    CallGuest(ctx, SYM(Game_FindLadder), {});
    ctx.r[3] = arg;
    if (R32(player + kPlayerFlags) & kOnLadder) {
        GUEST_ORIG(Game_LadderMove)(ctx, base);
    } else if (R32(kOnGround)) {
        GUEST_ORIG(Game_WalkMove)(ctx, base);
    } else {
        GUEST_ORIG(Game_AirMove)(ctx, base);
    }
}

// where the player gets in this time, with everything a move writes put back after
Point TryMove(uint32_t arg, float seconds, PPCContext& ctx, uint8_t* base) {
    uint32_t player = R32(R32(kMove));
    if (seconds <= 0.0f) return ReadPoint(player);
    const std::pair<uint32_t, uint32_t> written[] = {
        {player, kPlayerBytes}, {R32(kMove), kPmoveBytes}, {kLocals, kLocalsBytes}};
    std::vector<uint8_t> kept;
    for (auto [at, bytes] : written) kept.insert(kept.end(), Host(at), Host(at) + bytes);
    uint32_t event = R32(player + kEventCount);
    MoveOn(arg, seconds, ctx, base);
    Point place = ReadPoint(player);
    place[2] -= SteppedUp(player, event);
    const uint8_t* from = kept.data();
    for (auto [at, bytes] : written) {
        std::memcpy(Host(at), from, bytes);
        from += bytes;
    }
    return place;
}

void StepPlayer(PPCFunc* move, PPCContext& ctx, uint8_t* base) {
    if (g_walk->moving) return move(ctx, base);  // one move going on as another, as a jump does
    g_walk->moving = g_walk->walked = true;
    uint32_t arg = uint32_t(ctx.r[3]);
    std::memcpy(g_walk->view_axes, Host(kLocals), kViewAxesBytes);
    uint32_t frame = R32(kMoveSeconds);
    bool first = true;
    for (int step : g_walk->clock.due) {
        float seconds = float(step) * 0.001f;
        if (first) {
            StoreFloat(kMoveSeconds, seconds);
            move(ctx, base);
        } else {
            MoveOn(arg, seconds, ctx, base);
        }
        first = false;
    }
    float since = float((g_walk->clock.waiting_ms + g_walk->clock.uncounted_ms) * 0.001);
    g_walk->shown = TryMove(arg, since, ctx, base);
    W32(kMoveSeconds, frame);
    // its legs and bob go by the step's speed until the next one
    uint32_t speed = R32(R32(kMove)) + kSpeed;
    if (g_walk->clock.due.empty()) {
        WritePoint(speed, g_walk->speed);
    } else {
        g_walk->speed = ReadPoint(speed);
    }
    g_walk->moving = false;
}

// from where it was drawn to its last step, along with whatever pushed it since. False if something else put it there
bool PutBackPlayer(uint32_t player) {
    Point now = ReadPoint(player);
    Point push;
    for (uint32_t i = 0; i < 3; i++) push[i] = now[i] - g_walk->shown[i];
    if (!g_walk->placed || std::hypot(push[0], push[1], push[2]) > kFarthestPush) return false;
    for (uint32_t i = 0; i < 3; i++) g_walk->at[i] += push[i];
    WritePoint(player, g_walk->at);
    return true;
}

}  // namespace

PPC_FUNC(GUEST(Game_WalkMove)) { StepPlayer(GUEST_ORIG(Game_WalkMove), ctx, base); }
PPC_FUNC(GUEST(Game_AirMove)) { StepPlayer(GUEST_ORIG(Game_AirMove), ctx, base); }
PPC_FUNC(GUEST(Game_LadderMove)) { StepPlayer(GUEST_ORIG(Game_LadderMove), ctx, base); }

// before a player that got less far than its speed is slowed to match. True keeps the speed of one between steps
bool KeepSpeedBetweenSteps(PPCContext&, uint8_t*) {
    if (g_walk->walked) StoreFloat(kMoveSeconds, StepSeconds());
    return g_walk->walked && g_walk->clock.due.empty();
}

// (pmove): the player's whole move
PPC_FUNC(GUEST(Game_Pmove)) {
    uint32_t player = R32(uint32_t(ctx.r[3]));
    int ms = int(R32(uint32_t(ctx.r[3]) + kPmoveTime) - R32(player + kMoveEnd));
    if (ms <= 0) return GUEST_ORIG(Game_Pmove)(ctx, base);
    g_walk = &g_walks[player];
    Point speed = ReadPoint(player + kSpeed);
    if (!PutBackPlayer(player)) {
        g_walk->clock = {};
        g_walk->speed = speed;
    }
    AdvanceClock(ms, g_walk->clock);
    g_walk->walked = false;
    GUEST_ORIG(Game_Pmove)(ctx, base);
    g_walk->placed = g_walk->walked;
    if (!g_walk->walked) return;
    if (g_walk->clock.due.empty()) WritePoint(player + kSpeed, speed);
    g_walk->at = ReadPoint(player);
    WritePoint(player, g_walk->shown);
}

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

// the speed a move takes off, f0: 20, none on a frame without a step
void StepDeadSlide(PPCContext& ctx, uint8_t*) {
    if (!g_walk->moving && g_walk->clock.due.empty()) ctx.f[0] = 0.0;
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
void GrowStruggle(PPCContext& ctx, uint8_t*) { ctx.f[0] = std::pow(ctx.f[0], ctx.f[29] * 60.0 / GameSpeed()); }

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
    static uint64_t picks[4][3];  // split screen
    static int axis = 0;
    uint64_t& pick = picks[ClientIndex()][axis];
    if (!HoldFrame(ctx, base)) pick = ctx.r[3];
    ctx.r[3] = pick;
    axis = (axis + 1) % 3;
}

// a mounted gun's barrel as it fires, two random angles at r4
void HoldBarrelShake(PPCContext& ctx, uint8_t* base) {
    static float angles[4][2];  // split screen
    uint32_t at = uint32_t(ctx.r[4]);
    for (uint32_t i = 0; i < 2; i++) {
        float& angle = angles[ClientIndex()][i];
        if (!HoldFrame(ctx, base)) angle = GF(at + i * 4);
        StoreFloat(at + i * 4, angle);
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

// the real ms a frame lasts at least, r30, single player only. Slow motion takes a whole ms of game time from the
// shortest frame, so past a frame rate it ran too fast
void HoldSlowFrames(PPCContext& ctx, uint8_t*) {
    ctx.r[30] = std::max(int32_t(ctx.r[30]), int32_t(std::ceil(1.0 / GameSpeed())));
}

// Sounds. A new one that finds every voice taken tries again each frame and is dropped after ten, and a playing one is
// stopped once it stood still for five. Only the console's frames count

namespace {

// milliseconds of this sound update and the one before
constexpr uint32_t kSoundNow = ByImage(0x8290CA30, 0x82A898BC);
constexpr uint32_t kSoundBefore = ByImage(0x8290CA2C, 0x82A898B8);
constexpr uint32_t kShortFrame = 16;

uint64_t ConsoleFrame(uint32_t ms) { return uint64_t(ms) * 60 / 1000; }

}  // namespace

// before the wait or the count of sound updates goes up by one, in r11
void HoldSoundWait(PPCContext& ctx, uint8_t*) {
    uint32_t now = R32(kSoundNow);
    uint32_t before = R32(kSoundBefore);
    if (now - before < kShortFrame && ConsoleFrame(now) == ConsoleFrame(before)) ctx.r[11]--;
}

// Cameras and guns that go some of the way to where they should be each frame

namespace {

// how many of the console's frames fit in this one
double GameFrames() { return R32(kGameMs) / (ConsoleFrames::kMs * GameSpeed()); }
double RealFrames() { return std::max(R32(kFrameMs), 1u) / ConsoleFrames::kMs; }

// how much of the way to go this frame, where the game goes `share`, a rate times the frame's seconds
double EaseShare(double share) {
    double frames = GameFrames();
    return 1.0 - std::pow(std::max(1.0 - share / frames, 0.0), frames);
}

// a step the game worked out from how far is left
double EaseStep(double step, double left) { return left != 0.0 ? left * EaseShare(step / left) : step; }

// how far a target went since the last frame, none if it was not followed then
double Moved(uint32_t follower, double target) {
    struct Last {
        uint32_t frame;
        double target;
    };
    static std::unordered_map<uint32_t, Last> lasts;  // by where the game keeps what follows it
    uint32_t frame = R32(kFrameCount);
    Last& last = lasts[follower];
    double moved = last.frame + 1 == frame ? target - last.target : 0.0;
    last = {frame, target};
    return moved;
}

// how far from its target something ends up, `away` from it now, going `share` of the way each console frame. Behind a
// target that keeps moving it lags as far as on the console
double EaseAway(double away, double moved, double share, double frames) {
    double left = std::pow(std::max(1.0 - share, 0.0), frames);
    return (away + moved) * left - moved * (1.0 - share) * (1.0 - left) / (share * frames);
}

}  // namespace

// A jeep's camera

namespace {

constexpr uint32_t kViewHeight = ByImage(0x82AB52F4, 0x82CA1B14);
constexpr uint32_t kChaseHeight = ByImage(0x82BE3440, 0x82CA5F9C);

// before the height f0 goes f12 of the f13 left, each frame whatever its length
void EaseHeight(PPCContext& ctx, uint32_t height) {
    double share = ctx.f[12];
    if (share <= 0.0) return;
    double target = ctx.f[0] + ctx.f[13];
    double moved = Moved(height + ClientIndex(), target);  // split screen players share the height
    double away = EaseAway(-ctx.f[13], moved, share, RealFrames());
    ctx.f[13] = (target + away - ctx.f[0]) / share;
}

}  // namespace

void EaseViewHeight(PPCContext& ctx, uint8_t*) { EaseHeight(ctx, kViewHeight); }
void EaseChaseHeight(PPCContext& ctx, uint8_t*) { EaseHeight(ctx, kChaseHeight); }

// before the driver's view goes f1 of the way from the angles at r4 to those at r5
void EaseDriverView(PPCContext& ctx, uint8_t*) {
    double frames = GameFrames();
    double share = ctx.f[1] / frames;
    if (share <= 0.0) return;
    for (uint32_t i = 0; i < 12; i += 4) {
        uint32_t from = uint32_t(ctx.r[4]) + i;
        uint32_t to = uint32_t(ctx.r[5]) + i;
        double target = GF(to);
        double away = std::remainder(GF(from) - target, 360.0);
        double moved = std::remainder(Moved(from, target), 360.0);
        StoreFloat(to, float(target + EaseAway(away, moved, share, frames)));
    }
    ctx.f[1] = 1.0;
}

// a tank's view pulls back, single player only: f13 is the f2 left times the seconds, f11 the rate
void EasePullBack(PPCContext& ctx, uint8_t*) { ctx.f[13] = EaseStep(ctx.f[13] * ctx.f[11], ctx.f[2]) / ctx.f[11]; }

// The gun in the player's hands

// it moves and turns as the player runs, the step f0 from f11 to f12
void EaseGunMove(PPCContext& ctx, uint8_t*) { ctx.f[0] = EaseStep(ctx.f[0], ctx.f[12] - ctx.f[11]); }

// how steady the scope is, and a tank's sight, the step f9 of the f0 left
void EaseSight(PPCContext& ctx, uint8_t*) { ctx.f[9] = EaseStep(ctx.f[9], ctx.f[0]); }

// How it and a mounted gun sway behind the view. The game rounds their angles down each frame, so short frames hold
// them back. They sway in the console's steps, and each frame draws a try of the time since the last one

PPC_EXTERN_FUNC(GUEST_ORIG(Game_SwayGun));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_SwayMountedGun));

namespace {

using Angles = std::array<float, 3>;
using Swayed = std::array<float, 4>;  // moved then turned, across and up

struct SwayAt {
    uint32_t view;    // the angles it sways behind
    uint32_t before;  // those of the last time
    uint32_t moved;
    uint32_t turned;
};

struct SwaySteps {
    Clock clock;
    Angles before{};  // the view at the last step
    Angles seen{};    // and as drawn
    Swayed after{};   // where the last step left the gun
    Swayed shown{};
};

// a client's view and the gun in its hands
constexpr uint32_t kView = ByImage(0x82A99F50, 0x82C7E830);
constexpr uint32_t kViewBytes = ByImage(0x16D0, 0x18E0);
constexpr uint32_t kViewMs = ByImage(0x82A95240, 0x82BA13E4);  // its frame's
constexpr uint32_t kPlayerAngles = ByImage(0xAC, 0xCC);

Angles ReadAngles(uint32_t at) { return {GF(at), GF(at + 4), GF(at + 8)}; }

void WriteAngles(uint32_t at, const Angles& a) {
    for (uint32_t i = 0; i < 3; i++) StoreFloat(at + i * 4, a[i]);
}

Swayed ReadSway(const SwayAt& at) { return {GF(at.moved), GF(at.moved + 4), GF(at.turned), GF(at.turned + 4)}; }

void WriteSway(const SwayAt& at, const Swayed& s) {
    for (uint32_t i = 0; i < 2; i++) {
        StoreFloat(at.moved + i * 4, s[i]);
        StoreFloat(at.turned + i * 4, s[i + 2]);
    }
}

// the view with this share of its turn still to come
Angles TurnedBack(const Angles& view, const Angles& turned, double share) {
    Angles a;
    for (size_t i = 0; i < 3; i++) a[i] = float(view[i] - turned[i] * share);
    return a;
}

// sway(ms) is the game's own. A mounted gun takes the view's turn in a frame as it is, so a try gives it a whole step's
template <typename Sway>
void StepSway(const SwayAt& at, int msec, bool mounted, Sway sway) {
    static std::unordered_map<uint32_t, SwaySteps> guns;  // by where the game keeps them
    SwaySteps& s = guns[at.moved];
    Angles before = ReadAngles(at.before);
    if (before == s.seen && ReadSway(at) == s.shown) {
        WriteSway(at, s.after);
        before = s.before;
    } else {
        s.clock = {};
    }
    AdvanceClock(msec, s.clock);
    int waiting = s.clock.waiting_ms;
    double since = waiting;
    for (int step : s.clock.due) since += step;
    if (since == 0.0) return;
    Angles view = ReadAngles(at.view);
    Angles turned;
    for (size_t i = 0; i < 3; i++) turned[i] = float(std::remainder(view[i] - before[i], 360.0));
    for (int step : s.clock.due) {
        WriteAngles(at.before, TurnedBack(view, turned, step / since));
        sway(step);
    }
    s.after = ReadSway(at);
    s.before = TurnedBack(view, turned, waiting / since);
    if (waiting) {
        WriteAngles(at.before, TurnedBack(view, turned, (mounted ? NextStep(s.clock) : waiting) / since));
        sway(waiting);
    }
    s.shown = ReadSway(at);
    s.seen = view;
    // it does not sway down the sights
    if (ReadAngles(at.before) == view) return;
    WriteAngles(at.before, before);
    s.before = s.seen = before;
    s.clock = {};
}

}  // namespace

PPC_FUNC(GUEST(Game_SwayGun)) {
    uint32_t view = kView + ClientIndex() * kViewBytes;
    uint32_t msec = R32(kViewMs);
    StepSway({view, view + 0x10, view + 0x34, view + 0x20}, int(msec), false, [&](int ms) {
        StepTiming timing(ms);
        W32(kViewMs, uint32_t(ms));
        GUEST_ORIG(Game_SwayGun)(ctx, base);
    });
    W32(kViewMs, msec);
}

// (player, view before, moved after a word, turned, , ms, weapon)
PPC_FUNC(GUEST(Game_SwayMountedGun)) {
    std::array<uint64_t, 7> args;
    std::copy_n(&ctx.r[3], args.size(), args.begin());
    SwayAt at{uint32_t(args[0]) + kPlayerAngles, uint32_t(args[1]), uint32_t(args[2]) + 4, uint32_t(args[3])};
    StepSway(at, int32_t(args[5]), true, [&](int ms) {
        std::copy(args.begin(), args.end(), &ctx.r[3]);
        ctx.r[8] = uint32_t(ms);
        GUEST_ORIG(Game_SwayMountedGun)(ctx, base);
    });
}

// Particles, which step every frame. The console steps an emitter only once a delay for its distance has passed, from
// 1/30 of a second near the view to 0.3 far off, so smoke and fire moved at 20 fps or less however fast the game ran.
// What bends a particle's path, and what thins particles out when there are too many, still go by the console's steps,
// so paths run through the console's own points.

namespace {

constexpr uint32_t kThinning = ByImage(0x8290A988, 0x82A87618);  // 0 to 1, by how many pixels they cover

// emitter
constexpr uint32_t kParticleBytes = 0x78;
constexpr uint32_t kAgeAt = 0x85;  // bytes, where a particle keeps each; its place comes first
constexpr uint32_t kSpeedAt = 0x8A;
constexpr uint32_t kSpinAt = 0x8C;
constexpr uint32_t kDelay = 0xA8;  // seconds from its last step to its next, 0 when new

// effect
constexpr uint32_t kEffectDef = 0x48;
constexpr uint32_t kDefSpeed = 0x68;  // its seconds in one of the game's

// a part of an emitter's step that goes by how often it comes
struct StepPart {
    uint32_t part;
    uint32_t changes;  // where the emitter keeps the place of what it changes over time
    uint32_t floats;
};
constexpr StepPart kStepParts[] = {
    {ByImage(0x82101CB0, 0x82113B08), kSpeedAt, 3},  // a force
    {ByImage(0x82101F38, 0x82113D90), kSpeedAt, 3},  // drag
    {ByImage(0x82101FC0, 0x82113E18), kSpinAt, 1},   // drag on its spin
    {ByImage(0x821031A0, 0x82114FF8), kSpeedAt, 3},  // turbulence
    {ByImage(0x82103610, 0x82115468), 0, 0},         // the effects it leaves behind it
    {ByImage(0x821041F8, 0x82116018), 0, 0},         // what it hits in the level
};

// an emitter's console steps, all in its own seconds
struct EmitterSteps {
    bool born = false;    // in this frame, a step of no time
    int frames = 0;       // of the console's, up to the next step
    double wait = 0.0;    // from the last step to the next
    double since = 0.0;   // the last step
    double passed = 0.0;  // the length of the steps that end in this frame
    double roll = 0.0;    // 0 to 1, what the step's thinning goes by
};
std::unordered_map<uint32_t, EmitterSteps> g_emitters;  // by address
EmitterSteps* g_emitter = nullptr;                      // the one in its step

// a step is the console's first whole frames past the delay
double EmitterWait(EmitterSteps& s, double delay, double speed) {
    auto [longer, shorter] = ConsoleFrameMs();
    double wait = 0.0;
    do {
        wait += (++s.frames % 3 ? longer : shorter) * 0.001 * speed;
    } while (wait < delay - 1e-6);
    return wait;
}

double NextRoll() {
    static double roll = 0.0;
    roll += 0.6180339887;  // the golden ratio spreads rolls evenly
    roll -= std::floor(roll);
    return roll;
}

}  // namespace

// before the emitter at r30, of the effect at r25, keeps the delay until its next step, f1, f29 seconds after its last
void PaceEmitter(PPCContext& ctx, uint8_t*) {
    constexpr double kHalfMs = 0.0005;  // rounding never loses a step that ends on a frame
    uint32_t emitter = uint32_t(ctx.r[30]);
    EmitterSteps& s = g_emitters[emitter];
    g_emitter = &s;
    bool born = GF(emitter + kDelay) >= 0.0f;
    if (born) s = {};
    s.born = born;
    s.passed = 0.0;
    if (ctx.f[29] > 0.0) {
        double speed = GF(R32(uint32_t(ctx.r[25]) + kEffectDef) + kDefSpeed);
        if (s.wait == 0.0) s.wait = EmitterWait(s, ctx.f[1], speed);
        s.since += ctx.f[29];
        while (s.since + kHalfMs >= s.wait) {
            s.since -= s.wait;
            s.passed += s.wait;
            s.wait = EmitterWait(s, ctx.f[1], speed);
        }
    }
    if (born || s.passed > 0.0) s.roll = NextRoll();
    ctx.f[1] = -1.0;  // steps every frame, and is not new
}

// before a part of an emitter's step, r11, runs for the frame's seconds, f29, on particles r4 to r5. A step part takes
// the console's whole step when it ends, a particle made since the last one its share, and what it does to a speed
// moves the particle as if it came on time. True skips the part
bool StepForces(PPCContext& ctx, uint8_t*) {
    uint32_t part = uint32_t(ctx.r[11]);
    auto step = std::find_if(std::begin(kStepParts), std::end(kStepParts), [&](auto& p) { return p.part == part; });
    const EmitterSteps& s = *g_emitter;
    if (step == std::end(kStepParts) || s.born) return false;
    if (s.passed == 0.0) return true;
    double seconds = ctx.f[29];
    uint32_t first = uint32_t(ctx.r[4]);
    uint32_t end = uint32_t(ctx.r[5]);
    uint32_t emitter = uint32_t(ctx.r[6]);
    uint32_t bytes = R32(emitter + kParticleBytes);
    uint32_t age_at = kernel::R8(emitter + kAgeAt);
    uint32_t changes = step->floats ? kernel::R8(emitter + step->changes) : 0;
    struct Before {
        float age;
        float values[3];
    };
    std::vector<Before> before;
    // how much of the step a particle was there for
    auto share = [&](const Before& b) { return (b.age + seconds - s.since) / s.passed; };
    constexpr double kWhole = 1.0 + 1e-3;
    for (uint32_t p = first; p < end; p += bytes) {
        Before b{GF(p + age_at), {}};
        for (uint32_t i = 0; i < step->floats; i++) b.values[i] = GF(p + changes + i * 4);
        if (share(b) < kWhole) StoreFloat(p + age_at, 0.0f);  // its first step, which some parts tell by its age
        before.push_back(b);
    }
    ctx.f[2] = float(s.passed);
    CallGuest(ctx, part, {uint32_t(ctx.r[3]), first, end, emitter, uint32_t(ctx.r[7])});
    auto b = before.begin();
    for (uint32_t p = first; p < end; p += bytes, b++) {
        if (share(*b) < kWhole && GF(p + age_at) == 0.0f) StoreFloat(p + age_at, b->age);
        for (uint32_t i = 0; i < step->floats; i++) {
            uint32_t at = p + changes + i * 4;
            float gained = float((GF(at) - b->values[i]) * std::clamp(share(*b), 0.0, 1.0));
            StoreFloat(at, b->values[i] + gained);
            if (step->changes == kSpeedAt) StoreFloat(p + i * 4, GF(p + i * 4) + gained * float(s.since));
        }
    }
    return true;
}

// before a step hurries some of an emitter's particles to their end, f1 how many
void HurryOnSteps(PPCContext& ctx, uint8_t*) {
    if (g_emitter->passed == 0.0) ctx.f[1] = 0.0;
}

// how many particles an emitter makes, f1: f30 a second for f31 seconds and f29 left over. The game cuts them at
// random in every step, what is left over with them, until none add up to one; one roll holds for a console step here
bool ThinEmission(PPCContext& ctx, uint8_t*) {
    double thinning = std::clamp(ctx.f[1] * GF(kThinning), 0.0, 1.0);
    double kept = g_emitter->roll < thinning ? 1.0 - thinning : 1.0;
    double left = g_emitter->passed > 0.0 ? ctx.f[29] * kept : ctx.f[29];
    ctx.f[1] = float(ctx.f[30] * ctx.f[31] * kept + left);
    return true;
}

// Physics. The world takes the shared steps of a 60th of a second whatever the frame rate, as hinged gates and doors
// pushed by a tank and ragdolls behave differently in short frames. A ragdoll writes its bones only on steps while the
// corpse's animation is built into the same bones every frame, so after the game frame they, every physics object and
// the wheels of every physics vehicle are put between their last two steps.

PPC_EXTERN_FUNC(GUEST_ORIG(Game_PhysicsFrame));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_MakeRagdoll));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_RagdollStep));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_PhysicsObjects));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_WheelStep));

namespace {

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
constexpr uint32_t kBoneHeight = 56;  // in its matrix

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
std::unordered_set<uint32_t> g_carried;  // vehicles a cutscene's animation moved this frame

void PlaceObject(PPCContext& ctx, uint32_t entity, const uint8_t* matrix) {
    std::memcpy(Host(entity + kMatrix), matrix, kMatrixBytes);
    CallGuest(ctx, SYM(Game_PlaceObject), {entity});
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
    // at rest or gone
    auto still = [](const auto& e) { return e.second.step != g_step; };
    std::erase_if(g_ragdolls, still);
    std::erase_if(g_objects, still);
    std::erase_if(g_wheels, still);
    float t = Between();
    for (auto& [entity, o] : g_objects) {
        // already where it really is
        if (std::memcmp(o.before, o.after, kMatrixBytes) == 0) continue;
        BlendMatrix(o.before, o.after, t, o.shown);
        PlaceObject(ctx, entity, o.shown);
        // the game builds the matrix again from the angles
        std::memcpy(o.shown, Host(entity + kMatrix), kMatrixBytes);
        o.drawn = true;
    }
    for (auto& [entity, r] : g_ragdolls) {
        // a first step has nothing to blend from, so its bones are drawn as they are, over the frame's animated ones
        if (r.bones.before.size() != r.bones.after.size()) r.bones.before = r.bones.after;
        ShowBones(entity, r.bones, t);
    }
    for (auto& [entity, w] : g_wheels) ShowWheels(entity, w, t);
    g_carried.clear();
}

}  // namespace cod3

// (ragdoll, entity): stands the skeleton with its arms out to measure it and leaves it like that. The console's physics
// moves it before it is drawn, but here a frame can come without a step
PPC_FUNC(GUEST(Game_MakeRagdoll)) {
    BoneSpan span = BonesOf(uint32_t(ctx.r[4]));
    std::vector<uint8_t> bones(Host(span.at), Host(span.at) + span.bytes);
    GUEST_ORIG(Game_MakeRagdoll)(ctx, base);
    std::copy(bones.begin(), bones.end(), Host(span.at));
}

// (ragdoll, entity) f1 seconds: the entity and its bones follow the ragdoll's bodies, blended in from the animation at
// first
PPC_FUNC(GUEST(Game_RagdollStep)) {
    uint32_t entity = uint32_t(ctx.r[4]);
    uint32_t frame = R32(kFrameCount);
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
    uint32_t count = R32(kObjectCount);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t entity = R32(R32(kObjects + i * 4) + kObjectEntity);
        if (R32(entity + kFlags) & kUnplaced) continue;
        KeepObject(entity);
    }
}

#if HAS_Game_CarryVehicle
PPC_EXTERN_FUNC(GUEST_ORIG(Game_CarryVehicle));

// (physics vehicle, origin, angles, velocity): each frame a cutscene's animation moves it
PPC_FUNC(GUEST(Game_CarryVehicle)) {
    g_carried.insert(R32(uint32_t(ctx.r[3]) + kPhysicsEntity));
    GUEST_ORIG(Game_CarryVehicle)(ctx, base);
}
#endif

// (physics vehicle) f1 seconds: each physics step, its wheel and suspension bones
PPC_FUNC(GUEST(Game_WheelStep)) {
    uint32_t physics = uint32_t(ctx.r[3]);
    uint32_t entity = R32(physics + kPhysicsEntity);
    BoneSpan span = BonesOf(entity);
    std::vector<std::pair<uint32_t, uint32_t>> heights;  // address and value, as the animation has them
    if (g_carried.contains(entity)) {
        for (uint32_t i = 0; i < kWheels; i++) {
            uint32_t at = WheelAt(int32_t(R32(physics + kWheelBones + i * 4)));
            if (at < span.bytes) heights.push_back({span.at + at + kBoneHeight, R32(span.at + at + kBoneHeight)});
        }
    }
    GUEST_ORIG(Game_WheelStep)(ctx, base);
    // the body is put back every frame but its spin is not, which throws its suspension from one end to the other
    for (auto [at, height] : heights) W32(at, height);
    WheelSteps& w = g_wheels[entity];
    if (w.handle != HandleOf(entity) || w.step + 1 != g_step) w = {};
    w.handle = HandleOf(entity);
    w.step = g_step;
    KeepBones(entity, w.bones);
    for (uint32_t i = 0; i < kWheels; i++) w.wheels[i] = int32_t(R32(physics + kWheelBones + i * 4));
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

// Vehicles, which think in the shared steps of a 60th of a second whatever the frame rate, as their driving breaks with
// short frames. The game frame sees them where they really are, as the vehicle's own push of what it overlaps runs
// every frame before its think. Only after the frame, once the physics moved them too, are they put between their last
// two poses to be drawn, their bones (wheels and suspension the think sets) between the last two step frames and their
// turrets between their last two aims, and put back before the next. What rides them, the player too, is put on them as
// drawn the same way.

PPC_EXTERN_FUNC(GUEST_ORIG(Game_AimBones));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_VehicleThink));

namespace {

constexpr uint32_t kRandSeed = ByImage(0x825F2E94, 0x825FC694);  // the aim bones shake a firing barrel with it
constexpr uint32_t kFrameNumber = ByImage(0x829C290C, 0x82B3ECF0);  // guns look for a clear shot in 3 of each 4
constexpr uint32_t kPlacePassenger = 0x8254D3C8;  // (player): on its seat, turning the view with the parent
// set while the client frame runs the player's vehicle think
constexpr uint32_t kInClientFrame = ByImage(0x82A2A0DC, 0x82BCBDB0);
constexpr uint32_t kEntities = 0x82A35CD4;  // pointers, 0 where one was deleted
constexpr uint32_t kEntityCount = 0x82A45CD4;
constexpr uint32_t kEntityList = 0x82BCC7FC;  // multiplayer's: a pointer to them, after a word
constexpr uint32_t kLevelEntities = 0x82C28264;
constexpr uint32_t kVehicleDefs = ByImage(0x829B1950, 0x82B2DC90);  // pointers by vehicle def index

// gentity
constexpr uint32_t kClient = ByImage(0x210, 0x200);
constexpr uint32_t kVehicle = ByImage(0x21C, 0x20C);
constexpr uint32_t kDriveMode = ByImage(0x26B, 0x25B);  // byte
constexpr uint8_t kPlayerDrives = 2;
constexpr uint32_t kLinkedTo = ByImage(0x394, 0x384);  // link record, its parent entity first
constexpr uint32_t kVehicleThink = 24;

// client
constexpr uint32_t kViewOrigin = 0x0;
constexpr uint32_t kClientFlags = 0xD0;
constexpr uint32_t kInVehicle = 0x100000;
constexpr uint32_t kSeat = 0x4F4;  // 0 drives
constexpr uint32_t kNoclip = ByImage(0x5AC, 0x7F8);
constexpr uint32_t kUfo = ByImage(0x5B0, 0x7FC);
constexpr uint32_t kButtons = 0x548;  // single player's, held in its last command
constexpr uint32_t kAttack = 1;

// vehicle def
constexpr uint32_t kDefPhysics = ByImage(0x20C, 0x21C);  // byte, set when the physics places it, not the think

// vehicle
constexpr uint32_t kVehicleOrigin = 0xC0;
constexpr uint32_t kVehicleAngles = 0xE0;
constexpr uint32_t kVehicleVelocity = 0x100;
constexpr uint32_t kDefIndex = 0x178;  // short
constexpr uint32_t kGunFiring = 0x180;  // ms until it can fire again
constexpr uint32_t kGunnerFiring = 0x188;
constexpr uint32_t kRecoil = ByImage(0x398, 0x37C);  // seconds left of the gun's
// the aim Game_AimBones draws: turret, barrel, gunner turret, gunner barrel, steering; multiplayer's two more after
constexpr uint32_t kSinglePlayerAim[] = {0x410, 0x414, 0x420, 0x424, 0x430};
constexpr uint32_t kMultiplayerAim[] = {0x3F0, 0x3F4, 0x400, 0x404, 0x410, 0x414, 0x418};
constexpr std::span<const uint32_t> kAimAngles = kMultiplayer ? std::span<const uint32_t>(kMultiplayerAim)
                                                              : std::span<const uint32_t>(kSinglePlayerAim);

// left then right, how far the think rolled each track's texture
constexpr uint32_t kTreadScroll = ByImage(0x53C, 0x51C);

using Aim = std::array<float, std::size(kMultiplayerAim)>;
using Treads = std::array<float, 2>;

// all its bones as the game frame left them and as drawn
struct FrameBones {
    uint32_t at = 0;
    std::vector<uint8_t> real;
    std::vector<uint8_t> shown;
};

struct VehicleSteps : Steps {
    Clock clock;  // multiplayer's own steps
    uint32_t vehicle = 0;
    uint32_t thought = 0;  // frame count its think last ran
    bool stepped = false;  // this frame
    uint32_t attack = 0;   // pressed since the last step
    uint32_t steps = 0;    // so far
    uint32_t shake = 0;    // the random seed its barrel shook with in the last one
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
    bool drawn_since = false;  // and not put back yet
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

void Place(PPCContext& ctx, uint32_t entity, uint32_t vehicle) {
    uint32_t origin = vehicle + kVehicleOrigin;
    CallGuest(ctx, SYM(Game_PlaceVehicle), {entity, origin, vehicle + kVehicleAngles, vehicle + kVehicleVelocity});
}

// Game_AimBones moves a recoiling barrel on from where it is, so never on one that is drawn recoiled already
class NoRecoil {
public:
    explicit NoRecoil(uint32_t vehicle) : at_(vehicle + kRecoil), left_(R32(at_)) { W32(at_, 0); }
    ~NoRecoil() { W32(at_, left_); }

private:
    uint32_t at_;
    uint32_t left_;
};

Aim ReadAim(uint32_t vehicle) {
    Aim aim{};
    for (size_t i = 0; i < kAimAngles.size(); i++) aim[i] = GF(vehicle + kAimAngles[i]);
    return aim;
}

void WriteAim(uint32_t vehicle, const Aim& aim) {
    for (size_t i = 0; i < kAimAngles.size(); i++) StoreFloat(vehicle + kAimAngles[i], aim[i]);
}

uint32_t EntityCount() { return R32(kMultiplayer ? kLevelEntities : kEntityCount); }

uint32_t EntityAt(uint32_t i) { return kMultiplayer ? R32(R32(kEntityList) + 4 + i * 4) : R32(kEntities + i * 4); }

const Clock& ClockOf(const VehicleSteps& s) { return kMultiplayer ? s.clock : g_clock; }

Treads ReadTreads(uint32_t vehicle) { return {GF(vehicle + kTreadScroll), GF(vehicle + kTreadScroll + 4)}; }

void WriteTreads(uint32_t vehicle, const Treads& treads) {
    for (uint32_t i = 0; i < 2; i++) StoreFloat(vehicle + kTreadScroll + i * 4, treads[i]);
}

// placed by its body and drawn between steps as a physics object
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
    float t = Between(ClockOf(s));
    s.shown = Lerp(s.before, s.after, t);
    if (!Physical(s.vehicle)) {
        SetVehiclePose(s.vehicle, s.shown);
        Place(ctx, entity, s.vehicle);
        SetVehiclePose(s.vehicle, s.after);
        WritePose(entity + kOldOrigin, entity + kOldAngles, s.drawn);
    }
    s.drawn = s.shown;
    ShowBones(entity, s.bones, t);
    // two steps in a frame leave its wheels a step behind there
    auto wheels = g_wheels.find(entity);
    if (wheels != g_wheels.end()) ShowWheels(entity, wheels->second, Between());

    NoRecoil no_recoil(s.vehicle);
    Aim drawn{};
    for (size_t i = 0; i < kAimAngles.size(); i++) drawn[i] = LerpAngle(s.aim_before[i], s.aim_after[i], t);
    WriteAim(s.vehicle, drawn);
    uint32_t seed = R32(kRandSeed);
    if (s.stepped) s.shake = seed;
    W32(kRandSeed, s.shake);
    CallGuest(ctx, SYM(Game_AimBones), {entity});
    W32(kRandSeed, seed);
    WriteAim(s.vehicle, s.aim_after);
    // read when drawn, so it stays drawn until the next frame
    for (uint32_t i = 0; i < 2; i++) {
        float from = s.treads_before[i];
        s.treads_shown[i] = from + (s.treads_after[i] - from) * t;
    }
    WriteTreads(s.vehicle, s.treads_shown);
    NoteShownBones(entity, s.frame_bones);
    s.drawn_since = true;
}

// what rides on it back with it, then the entity exactly as the frame left it
void Restore(uint32_t entity, VehicleSteps& s, PPCContext& ctx) {
    LoadBones(entity, s.frame_bones);
    if (Physical(s.vehicle)) return;
    Place(ctx, entity, s.vehicle);
    LoadReal(entity, s.real);
    CallGuest(ctx, SYM(Game_LinkEntity), {entity});
}

// a drawn vehicle where it really is, unless something moved it since
void PutBack(uint32_t entity, VehicleSteps& s, PPCContext& ctx) {
    s.drawn_since = false;
    if (ReadTreads(s.vehicle) == s.treads_shown) WriteTreads(s.vehicle, s.treads_after);
    bool moved = !Physical(s.vehicle) && !SamePose(EntityPose(entity), s.drawn);
    if (moved || !SamePose(VehiclePose(s.vehicle), s.after)) return;
    Restore(entity, s, ctx);
}

// A step sees attack if any frame since the last one had it. The mortar fires itself with a press one frame long
class AttackForStep {
public:
    explicit AttackForStep(VehicleSteps& s) {
        uint32_t player = kMultiplayer ? 0 : Player();
        uint32_t client = player ? R32(player + kClient) : 0;
        if (!client) return;
        at_ = client + kButtons;
        held_ = R32(at_);
        s.attack |= held_ & kAttack;
        if (!s.stepped) return;
        W32(at_, held_ | s.attack);
        s.attack = 0;
    }
    ~AttackForStep() {
        if (at_) W32(at_, held_);
    }

private:
    uint32_t at_ = 0;
    uint32_t held_ = 0;
};

void SetViewOrigin(uint32_t player, const float origin[3]) {
    uint32_t client = R32(player + kClient);
    for (uint32_t i = 0; i < 3; i++) StoreFloat(client + kViewOrigin + i * 4, origin[i]);
}

// the client frame's placing of the player, false where it leaves the player alone
bool PlacePlayer(PPCContext& ctx, uint32_t player) {
    uint32_t client = R32(player + kClient);
    if (R32(client + kNoclip) || R32(client + kUfo)) return false;
    if (kMultiplayer) {
        CallGuest(ctx, SYM(Game_PlaceDriver), {player});
        return true;
    }
    bool driving = (R32(client + kClientFlags) & kInVehicle) && !R32(client + kSeat);
    if (driving) {
        CallGuest(ctx, SYM(Game_PlaceDriver), {player});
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
        if (entity == Player() && !kMultiplayer) SetViewOrigin(entity, r.real.pose.origin);
        CallGuest(ctx, SYM(Game_LinkEntity), {entity});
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
        bool drawn = kMultiplayer ? s.drawn_since : s.thought + 1 == frame;
        if (drawn && Current(entity, s)) PutBack(entity, s, ctx);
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
    uint32_t count = EntityCount();
    for (uint32_t i = 0; i < count; i++) {
        uint32_t entity = EntityAt(i);
        uint32_t link = entity ? R32(entity + kLinkedTo) : 0;
        auto parent = link ? g_vehicles.find(R32(link)) : g_vehicles.end();
        if (parent == g_vehicles.end() || !parent->second.shown_now) continue;
        NoRecoil no_recoil(parent->second.vehicle);
        RiderSteps r;
        r.handle = HandleOf(entity);
        SaveReal(entity, r.real);
        if (entity != Player()) {
            CallGuest(ctx, SYM(Game_PlaceRider), {entity});
        } else if (!PlacePlayer(ctx, entity)) {
            continue;
        }
        r.shown = EntityPose(entity);
        g_riders[entity] = r;
    }
}

}  // namespace cod3

// (entity): poses its guns. Until a gun can fire again its barrel, and the hands on it, jump by a random bit each step.
// The Hostage jeep's timer stops running down, so its gun never came to rest after a shot
PPC_FUNC(GUEST(Game_AimBones)) {
    uint32_t vehicle = R32(uint32_t(ctx.r[3]) + kVehicle);
    if (kMultiplayer || !vehicle) return GUEST_ORIG(Game_AimBones)(ctx, base);
    uint32_t gun = R32(vehicle + kGunFiring);
    uint32_t gunner = R32(vehicle + kGunnerFiring);
    W32(vehicle + kGunFiring, 0);
    W32(vehicle + kGunnerFiring, 0);
    GUEST_ORIG(Game_AimBones)(ctx, base);
    W32(vehicle + kGunFiring, gun);
    W32(vehicle + kGunnerFiring, gunner);
}

// (entity, ms): a vehicle's think, each frame; a multiplayer player's once per command, which may come before the
// frame puts it back
PPC_FUNC(GUEST(Game_VehicleThink)) {
    uint32_t entity = uint32_t(ctx.r[3]);
    int msec = int32_t(ctx.r[4]);
    uint32_t vehicle = R32(entity + kVehicle);
    // the player's vehicle thinks in the client frame, its turn in the entity loop does nothing
    bool loop_turn = kernel::R8(entity + kDriveMode) == kPlayerDrives && !R32(kInClientFrame);
    if (msec <= 0 || !vehicle || loop_turn) return GUEST_ORIG(Game_VehicleThink)(ctx, base);
    VehicleSteps& s = g_vehicles[entity];
    if (kMultiplayer && s.drawn_since && Current(entity, s)) PutBack(entity, s, ctx);
    Pose now = VehiclePose(vehicle);
    uint32_t frame = R32(kFrameCount);
    bool again = s.thought == frame;
    bool late = kMultiplayer ? frame - s.thought > 1 : s.thought + 1 != frame;
    bool spawned = late || s.vehicle != vehicle || s.handle != HandleOf(entity);
    // the physics already moved the player's own one this frame
    bool moved = !again && !Physical(vehicle) && !SamePose(now, s.after);
    if (spawned || moved) {
        // or a script, a respawn or its driver put it somewhere else
        s.before = s.after = s.shown = s.drawn = now;
        s.aim_before = s.aim_after = ReadAim(vehicle);
        s.treads_before = s.treads_after = s.treads_shown = ReadTreads(vehicle);
        s.bones = {};
        s.vehicle = vehicle;
        s.handle = HandleOf(entity);
    }
    s.thought = frame;
    if (kMultiplayer) AdvanceClock(msec, s.clock);
    const std::vector<int>& due = kMultiplayer ? s.clock.due : g_clock.due;
    s.stepped = (kMultiplayer && again && s.stepped) || !due.empty();
    AttackForStep attack(s);
    uint32_t frame_number = R32(kFrameNumber);
    BoneSpan span = BonesOf(entity);
    std::vector<uint8_t> built(Host(span.at), Host(span.at) + span.bytes);  // by the frame, each step moves these
    bool first = true;
    for (int step : due) {
        if (!first && BonesOf(entity).at == span.at) {
            KeepBones(entity, s.bones);
            std::memcpy(Host(span.at), built.data(), span.bytes);
        }
        first = false;
        s.before = VehiclePose(vehicle);
        StepTiming timing(step);
        W32(kFrameNumber, ++s.steps);
        ctx.r[3] = entity;
        ctx.r[4] = uint32_t(step);
        GUEST_ORIG(Game_VehicleThink)(ctx, base);
        W32(kFrameNumber, frame_number);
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

// The player walking around an ally

PPC_EXTERN_FUNC(GUEST_ORIG(Game_HoldAtAlly));

// (player, ally): for the first second it takes all the player's speed but a push away, each move and so each step. The
// push goes by the frame's time
PPC_FUNC(GUEST(Game_HoldAtAlly)) {
    StepTiming timing(ConsoleFrameMs().longer);
    GUEST_ORIG(Game_HoldAtAlly)(ctx, base);
}
