// Particles step every frame. The console steps an emitter only once an interval for its distance has passed: 1/30 of
// a second on screen, 1/60 to 1/10 off it, so smoke and fire moved at 30 fps or less however fast the game ran.
// What bends a particle's path, and what thins particles out when there are too many, still go by the console's steps,
// so paths run through the console's own points.
#include <algorithm>
#include <cmath>
#include <iterator>
#include <vector>

#include "common/guest_float.h"
#include "common/image.h"
#include "common/think_steps.h"
#include "xdk/hle.h"

using cod3::ByImage;

namespace {

constexpr uint32_t kClock = ByImage(0x82A2ACD8, 0x82BCCA20);  // the effects' seconds
constexpr uint32_t kThinning = ByImage(0x8290A988, 0x82A87618);  // 0 to 1, by how many pixels they cover

// parts of a step that change a particle's speed: a force, drag on its flight and its spin, turbulence
constexpr uint32_t kForces[] = {
    ByImage(0x82101CB0, 0x82113B08),
    ByImage(0x82101F38, 0x82113D90),
    ByImage(0x82101FC0, 0x82113E18),
    ByImage(0x821031A0, 0x82114FF8),
};

// emitter
constexpr uint32_t kParticleBytes = 0x78;
constexpr uint32_t kSpeedAt = 0x8A;  // byte, where a particle keeps its speed; its place comes first

// seconds, the first whole frames past 1/30: three of 17, 17 and 16 ms, as two fall just short
double ConsoleStep() {
    auto [longer, shorter] = cod3::ConsoleFrameMs();
    int three = 2 * longer + shorter;
    int frames = 100 / three + 1;
    return frames * three / 3000.0;
}

// how many of the console's steps end in a frame of seconds that ends now
double StepsPassed(double seconds) {
    double now = GF(kClock);
    double step = ConsoleStep();
    return std::floor(now / step) - std::floor((now - seconds) / step);
}

}  // namespace

// (table, distance): the interval an emitter on screen waits between steps
PPC_FUNC(GUEST(Game_EmitterInterval)) { ctx.f[1] = 0.0; }

// (distance, index out): the interval for an emitter off screen or after a long frame
PPC_FUNC(GUEST(Game_EmitterIntervalFar)) { ctx.f[1] = 0.0; }

// before a part of an emitter's step, r11, runs for the frame's seconds, f29, on particles r4 to r5. A force waits for
// the console's step and takes all of it, then moves them for the time since as if it came on time; true skips it
bool StepForces(PPCContext& ctx, uint8_t*) {
    uint32_t part = uint32_t(ctx.r[11]);
    if (std::find(std::begin(kForces), std::end(kForces), part) == std::end(kForces)) return false;
    double steps = StepsPassed(ctx.f[29]);
    if (steps == 0.0) return true;
    uint32_t first = uint32_t(ctx.r[4]);
    uint32_t end = uint32_t(ctx.r[5]);
    uint32_t emitter = uint32_t(ctx.r[6]);
    uint32_t bytes = kernel::R32(emitter + kParticleBytes);
    uint32_t speed_at = kernel::R8(emitter + kSpeedAt);
    std::vector<float> before;
    for (uint32_t p = first; p < end; p += bytes) {
        for (uint32_t i = 0; i < 12; i += 4) before.push_back(GF(p + speed_at + i));
    }
    ctx.f[2] = float(steps * ConsoleStep());
    kernel::CallGuest(ctx, part, {uint32_t(ctx.r[3]), first, end, emitter, uint32_t(ctx.r[7])});
    float since = float(std::fmod(GF(kClock), ConsoleStep()));
    auto old = before.begin();
    for (uint32_t p = first; p < end; p += bytes) {
        for (uint32_t i = 0; i < 12; i += 4) {
            float gained = GF(p + speed_at + i) - *old++;
            cod3::StoreFloat(p + i, GF(p + i) + gained * since);
        }
    }
    return true;
}

// before a step of f29 seconds hurries some of an emitter's particles to their end, f1 how many
void HurryOnSteps(PPCContext& ctx, uint8_t*) {
    if (StepsPassed(ctx.f[29]) == 0.0) ctx.f[1] = 0.0;
}

// how many particles an emitter, r31, makes, f1: f30 a second for f31 seconds and f29 left over. The game cuts them at
// random in every step, what is left over with them, until none add up to one; one roll holds for a console step here
bool ThinEmission(PPCContext& ctx, uint8_t*) {
    double thinning = std::clamp(ctx.f[1] * GF(kThinning), 0.0, 1.0);
    double step = std::floor(GF(kClock) / ConsoleStep());
    double spread = (uint32_t(ctx.r[31]) + step) * 0.6180339887;  // the golden ratio spreads rolls evenly
    double roll = spread - std::floor(spread);
    double kept = roll < thinning ? 1.0 - thinning : 1.0;
    double left = StepsPassed(ctx.f[31]) ? ctx.f[29] * kept : ctx.f[29];
    ctx.f[1] = float(ctx.f[30] * ctx.f[31] * kept + left);
    return true;
}
