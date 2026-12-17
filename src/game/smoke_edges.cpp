// Soften Smoke Edges. The game fades particles out where they meet what is behind them, over a range each effect has.
// Off, it gets no range and draws them with its plain shaders.
#include "common/settings.h"
#include "xdk/hle.h"

using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(__imp__sub_82107110);
PPC_EXTERN_FUNC(__imp__sub_82108880);
PPC_EXTERN_FUNC(__imp__sub_8210A020);
PPC_EXTERN_FUNC(__imp__sub_8210B930);
PPC_EXTERN_FUNC(__imp__sub_8210D0F8);
PPC_EXTERN_FUNC(__imp__sub_8210E858);
PPC_EXTERN_FUNC(__imp__sub_8210FFE8);
PPC_EXTERN_FUNC(__imp__sub_821117B0);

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
PPC_FUNC(sub_82107110) { SetUp(__imp__sub_82107110, ctx, base); }
PPC_FUNC(sub_82108880) { SetUp(__imp__sub_82108880, ctx, base); }
PPC_FUNC(sub_8210A020) { SetUp(__imp__sub_8210A020, ctx, base); }
PPC_FUNC(sub_8210B930) { SetUp(__imp__sub_8210B930, ctx, base); }
PPC_FUNC(sub_8210D0F8) { SetUp(__imp__sub_8210D0F8, ctx, base); }
PPC_FUNC(sub_8210E858) { SetUp(__imp__sub_8210E858, ctx, base); }
PPC_FUNC(sub_8210FFE8) { SetUp(__imp__sub_8210FFE8, ctx, base); }
PPC_FUNC(sub_821117B0) { SetUp(__imp__sub_821117B0, ctx, base); }
