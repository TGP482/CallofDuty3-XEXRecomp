// The letterbox bars are quads on a 640x480 screen, moved half a pixel up and left for the console's pixel centres.
// Above 640x480 that leaves a gap at the right and bottom, so here those edges reach past the screen.
#include "common/guest_float.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(GUEST_ORIG(Game_ScreenQuad));

namespace {

constexpr float kLastColumn = 639.0f;
constexpr float kLastRow = 479.0f;

// a draw command's quad: four corners of x, y, u, v and colour
constexpr uint32_t kQuad = 0x10;
constexpr uint32_t kCorners = 4;
constexpr uint32_t kCornerBytes = 20;

void PastEdge(uint32_t at, float last) {
    if (GF(at) > last) cod3::StoreFloat(at, GF(at) + 1.0f);
}

}  // namespace

// (command): draws a screen quad
PPC_FUNC(GUEST(Game_ScreenQuad)) {
    uint32_t corner = uint32_t(ctx.r[3]) + kQuad;
    for (uint32_t i = 0; i < kCorners; i++, corner += kCornerBytes) {
        PastEdge(corner, kLastColumn);
        PastEdge(corner + 4, kLastRow);
    }
    GUEST_ORIG(Game_ScreenQuad)(ctx, base);
}
