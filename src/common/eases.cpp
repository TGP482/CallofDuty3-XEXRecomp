// Cameras and guns that go some of the way to where they should be each frame, as far as at the console's 60 a second
#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "common/think_steps.h"

using namespace cod3;

namespace {

constexpr uint32_t kGameMs = kFrameCount + 4;  // the frame's, less in slow motion
constexpr uint32_t kRealMs = kFrameCount + ByImage(8, 4);

// how many of the console's frames fit in this one
double GameFrames() { return kernel::R32(kGameMs) / (ConsoleFrames::kMs * GameSpeed()); }
double RealFrames() { return std::max(kernel::R32(kRealMs), 1u) / ConsoleFrames::kMs; }

// how much of the way to go this frame, where the game goes `share`, a rate times the frame's seconds
double EaseShare(double share) {
    double frames = GameFrames();
    return 1.0 - std::pow(std::max(1.0 - share / frames, 0.0), frames);
}

// the seconds that go as far at that rate
double EaseSeconds(double seconds, double rate) { return rate > 0.0 ? EaseShare(seconds * rate) / rate : seconds; }

// a step the game worked out from how far is left
double EaseStep(double step, double left) { return left != 0.0 ? left * EaseShare(step / left) : step; }

// how far a target went since the last frame, none if it was not followed then
double Moved(uint32_t follower, double target) {
    struct Last {
        uint32_t frame;
        double target;
    };
    static std::unordered_map<uint32_t, Last> lasts;  // by where the game keeps what follows it
    uint32_t frame = kernel::R32(kFrameCount);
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
    double away = EaseAway(-ctx.f[13], Moved(height, target), share, RealFrames());
    ctx.f[13] = (target + away - ctx.f[0]) / share;
}

}  // namespace

void EaseViewHeight(PPCContext& ctx, uint8_t*) { EaseHeight(ctx, kViewHeight); }
void EaseChaseHeight(PPCContext& ctx, uint8_t*) { EaseHeight(ctx, kChaseHeight); }

// before the driver's view goes f1 of the way from the angles at r5 to those at r6
void EaseDriverView(PPCContext& ctx, uint8_t*) {
    double frames = GameFrames();
    double share = ctx.f[1] / frames;
    for (uint32_t i = 0; i < 12; i += 4) {
        uint32_t from = uint32_t(ctx.r[5]) + i;
        uint32_t to = uint32_t(ctx.r[6]) + i;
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

// it sways behind the view, f8 seconds at the rate f26
void EaseSway(PPCContext& ctx, uint8_t*) { ctx.f[8] = EaseSeconds(ctx.f[8], ctx.f[26]); }

// it moves and turns as the player runs, the step f0 from f11 to f12
void EaseGunMove(PPCContext& ctx, uint8_t*) { ctx.f[0] = EaseStep(ctx.f[0], ctx.f[12] - ctx.f[11]); }

// how steady the scope is, and a tank's sight, the step f9 of the f0 left
void EaseSight(PPCContext& ctx, uint8_t*) { ctx.f[9] = EaseStep(ctx.f[9], ctx.f[0]); }

// A mounted gun, which sways too, f8 seconds at the rate f21
void EaseMountedSway(PPCContext& ctx, uint8_t*) { ctx.f[8] = EaseSeconds(ctx.f[8], ctx.f[21]); }

// by how far the view turned in the frame, f26 up and f30 across
void ScaleMountedTurn(PPCContext& ctx, uint8_t*) {
    ctx.f[26] /= RealFrames();
    ctx.f[30] /= RealFrames();
}
