// Particles at full size. The game draws them at half size and scales them up around the edges of what is in front,
// in steps of the console's pixels that show as a comb at a higher resolution.
#include <bit>

#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(__imp__sub_8213E3A0);
PPC_EXTERN_FUNC(__imp__sub_824243C8);

namespace {

// how far the two copies between the sizes shift their quad, for half size pixels
constexpr uint32_t kDepthShiftX = 0x8207C8FC;  // pixels
constexpr uint32_t kDepthShiftY = 0x8207C900;
constexpr uint32_t kPictureShiftX = 0x82001904;  // half pixels
constexpr uint32_t kPictureShiftY = 0x82001900;

// keeps the picture's four taps, half a pixel apart, in the one pixel they now copy
constexpr float kShift = 0.05f;

bool g_making_targets = false;

void StoreFloat(uint32_t at, float v) { W32(at, std::bit_cast<uint32_t>(v)); }

}  // namespace

// makes the particles' targets, half the size of the screen
PPC_FUNC(sub_824243C8) {
    StoreFloat(kDepthShiftX, kShift);
    StoreFloat(kDepthShiftY, -kShift);
    StoreFloat(kPictureShiftX, 2 * kShift);
    StoreFloat(kPictureShiftY, -2 * kShift);
    g_making_targets = true;
    __imp__sub_824243C8(ctx, base);
    g_making_targets = false;
}

// the screen's target, its width and height first
PPC_FUNC(sub_8213E3A0) {
    __imp__sub_8213E3A0(ctx, base);
    if (!g_making_targets) return;
    static const uint32_t doubled = mem::AllocSystem(8);
    uint32_t screen = uint32_t(ctx.r[3]);
    W32(doubled, R32(screen) * 2);
    W32(doubled + 4, R32(screen + 4) * 2);
    ctx.r[3] = doubled;
}
