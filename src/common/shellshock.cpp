// Shellshock steps its fade, grain and shake on every drawn frame, over too soon at high frame rates. Here they step
// 60 times a second, as on the console.
#include "common/think_steps.h"

PPC_EXTERN_FUNC(GUEST_ORIG(Game_ShockEffect));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_ShockShake));

namespace {

using namespace cod3;

// a word per client
constexpr uint32_t kActive = ByImage(0x82A2AC00, 0x82BCC8E8);
constexpr uint32_t kFadeStep = ByImage(0x82A2AC04, 0x82BCC938);

constexpr uint32_t kGrainTime = ByImage(0x82912AF8, 0x82A8FA08);
constexpr float kGrainStep = 1.0f / 30.0f;
constexpr uint32_t kFrameMs = kFrameCount + 4;
constexpr uint32_t kClientIndex = 0x28;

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
    uint32_t client = kMultiplayer && view ? kernel::R32(view + kClientIndex) : 0;
    g_drawn = &g_shocks[client];
    g_axis = 0;
    AdvanceClock(int(kernel::R32(kFrameMs)), g_drawn->clock);
    if (kernel::R32(kActive + client * 4)) {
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
