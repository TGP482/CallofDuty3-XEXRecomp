// The physics world steps in 60ths of a second whatever the frame rate, as hinged gates and doors pushed by a tank
// and ragdolls behave differently in short frames.
#include <algorithm>
#include <cmath>

#include "common/think_steps.h"
#include "xdk/hle.h"

using namespace cod3;

PPC_EXTERN_FUNC(__imp__sub_824139B8);

namespace {

constexpr int kLongestFrameMs = 100;  // the physics never takes more than 0.1 s of a frame

Steps g_physics;  // game thread only

}  // namespace

// f1 seconds: physics objects, constraints and ragdolls, once a game frame
PPC_FUNC(sub_824139B8) {
    int msec = int(std::lround(ctx.f[1] * 1000.0));
    g_physics.waiting_ms = std::min(g_physics.waiting_ms + msec, kLongestFrameMs);
    while (g_physics.waiting_ms >= NextStep(g_physics)) {
        int step = TakeStep(g_physics);
        StepTiming timing(step);
        ctx.f[1] = float(step) * 0.001f;
        __imp__sub_824139B8(ctx, base);
    }
}
