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

// how far the picture's copy shifts its quad, in half pixels of the screen
constexpr uint32_t kPictureShiftX = 0x82001904;
constexpr uint32_t kPictureShiftY = 0x82001900;

// the console's 1.9374 halved, as the source is now the size of the screen
constexpr float kPictureShift = 0.9687f;

bool g_making_targets = false;

void StoreFloat(uint32_t at, float v) { W32(at, std::bit_cast<uint32_t>(v)); }

}  // namespace

// makes the particles' targets, half the size of the screen
PPC_FUNC(sub_824243C8) {
    StoreFloat(kPictureShiftX, -kPictureShift);
    StoreFloat(kPictureShiftY, kPictureShift);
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
