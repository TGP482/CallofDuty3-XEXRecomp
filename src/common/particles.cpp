// Particles at full size. The game draws them at half size and scales them up around the edges of what is in front,
// in steps of the console's pixels that show as a comb at a higher resolution.

#include "common/guest_float.h"
#include "common/image.h"
#include "d3d/fsr.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_ScreenTarget));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_ParticleTargets));

namespace {

using cod3::ByImage;
using cod3::StoreFloat;

// how far the picture's copy shifts its quad, in half pixels of the screen
constexpr uint32_t kPictureShiftX = ByImage(0x82001904, 0x820019A4);
constexpr uint32_t kPictureShiftY = ByImage(0x82001900, 0x820019A0);

// the console's 1.9374 halved, as the source is now the size of the screen
constexpr float kPictureShift = 0.9687f;

constexpr uint32_t kScreen = ByImage(0x8291100C, 0x82A8DF18);  // its width and height
constexpr double kConsolePixels = 520.0 * 312.0;  // the particles', half of 1040x624

bool g_making_targets = false;

}  // namespace

// makes the particles' targets, half the size of the screen
PPC_FUNC(GUEST(Game_ParticleTargets)) {
    StoreFloat(kPictureShiftX, -kPictureShift);
    StoreFloat(kPictureShiftY, kPictureShift);
    g_making_targets = true;
    GUEST_ORIG(Game_ParticleTargets)(ctx, base);
    g_making_targets = false;
}

// the screen's target, its width and height first
PPC_FUNC(GUEST(Game_ScreenTarget)) {
    GUEST_ORIG(Game_ScreenTarget)(ctx, base);
    if (!g_making_targets) return;
    static const uint32_t doubled = mem::AllocSystem(8);
    uint32_t screen = uint32_t(ctx.r[3]);
    W32(doubled, R32(screen) * 2);
    W32(doubled + 4, R32(screen + 4) * 2);
    ctx.r[3] = doubled;
}

// the pixels the particles drew last frame, r11, which thin them out past a number: as many as on the console
void CountConsolePixels(PPCContext& ctx, uint8_t*) {
    uint32_t height = R32(kScreen + 4);
    double scale = fsr::SceneScale(height);
    double pixels = double(R32(kScreen)) * height * scale * scale;
    ctx.r[11] = uint32_t(uint32_t(ctx.r[11]) * kConsolePixels / pixels);
}
