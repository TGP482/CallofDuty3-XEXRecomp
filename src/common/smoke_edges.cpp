// Soften Smoke Edges. The game fades particles out where they meet what is behind them, over a range each effect has.
// Off, it gets no range and draws them with its plain shaders.
#include "common/settings.h"
#include "xdk/hle.h"

using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_ParticleSetUp1));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_ParticleSetUp2));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_ParticleSetUp3));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_ParticleSetUp4));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_ParticleSetUp5));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_ParticleSetUp6));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_ParticleSetUp7));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_ParticleSetUp8));

namespace {

constexpr uint32_t kEmitter = 176;  // particles
constexpr uint32_t kFadeRange = 104;

void SetUp(PPCFunc* set_up, PPCContext& ctx, uint8_t* base) {
    if (cod3::Get().soften_smoke_edges) return set_up(ctx, base);
    uint32_t range = R32(R32(uint32_t(ctx.r[3])) + kEmitter) + kFadeRange;
    uint32_t own = R32(range);
    W32(range, 0);
    set_up(ctx, base);
    W32(range, own);
}

}  // namespace

// (draw, matrix): the shaders and constants of each kind of particle
PPC_FUNC(GUEST(Game_ParticleSetUp1)) { SetUp(GUEST_ORIG(Game_ParticleSetUp1), ctx, base); }
PPC_FUNC(GUEST(Game_ParticleSetUp2)) { SetUp(GUEST_ORIG(Game_ParticleSetUp2), ctx, base); }
PPC_FUNC(GUEST(Game_ParticleSetUp3)) { SetUp(GUEST_ORIG(Game_ParticleSetUp3), ctx, base); }
PPC_FUNC(GUEST(Game_ParticleSetUp4)) { SetUp(GUEST_ORIG(Game_ParticleSetUp4), ctx, base); }
PPC_FUNC(GUEST(Game_ParticleSetUp5)) { SetUp(GUEST_ORIG(Game_ParticleSetUp5), ctx, base); }
PPC_FUNC(GUEST(Game_ParticleSetUp6)) { SetUp(GUEST_ORIG(Game_ParticleSetUp6), ctx, base); }
PPC_FUNC(GUEST(Game_ParticleSetUp7)) { SetUp(GUEST_ORIG(Game_ParticleSetUp7), ctx, base); }
PPC_FUNC(GUEST(Game_ParticleSetUp8)) { SetUp(GUEST_ORIG(Game_ParticleSetUp8), ctx, base); }
