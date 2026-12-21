// Smoke and dust are drawn into a buffer of their own and laid over the frame through a filter made for the
// console's pixels: it blurs the buffer and only spares what stands in front on every other pixel. At a higher
// resolution that leaves a rim around characters, so the buffer is laid over as it was drawn.

#include "common/guest_float.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(__imp__sub_820CFBC8);
PPC_EXTERN_FUNC(__imp__sub_822E6040);

namespace {

constexpr uint32_t kFilterShader = 0x82909DC0;  // the pass's pixel shader, made at its first use
// the glow's last pass, on the same vertex shader: its texture times twice the x of constant 1
constexpr uint32_t kCopyShader = 0x8290A428;
constexpr float kCopyScale = 0.5f;
constexpr uint32_t kConstantBytes = 16;

thread_local bool t_laying = false;

}  // namespace

// (): lays the buffer over the frame
PPC_FUNC(sub_820CFBC8) {
    uint32_t filter = R32(kFilterShader);
    uint32_t copy = R32(kCopyShader);
    if (!copy) return __imp__sub_820CFBC8(ctx, base);
    W32(kFilterShader, copy);
    t_laying = true;
    __imp__sub_820CFBC8(ctx, base);
    t_laying = false;
    W32(kFilterShader, filter);
}

// (device, first, values, count): pixel shader constants; the pass sets 0 and 1
PPC_FUNC(sub_822E6040) {
    bool both = uint32_t(ctx.r[4]) == 0 && uint32_t(ctx.r[6]) >= 2;
    if (t_laying && both) cod3::StoreFloat(uint32_t(ctx.r[5]) + kConstantBytes, kCopyScale);
    __imp__sub_822E6040(ctx, base);
}
