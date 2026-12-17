// The letterbox bars are quads on a 640x480 screen, moved half a pixel up and left for the console's pixel centres.
// At a higher render scale that half pixel is a gap at the right and bottom, so here they sit on the screen's edges.
#include <bit>

#include "xdk/hle.h"

using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(__imp__sub_82153EA0);

namespace {

constexpr float kHalfPixel = 0.5f;

// a draw command's quad: four corners of x, y, u, v and colour, top left first
constexpr uint32_t kQuad = 0x10;
constexpr uint32_t kCorners = 4;
constexpr uint32_t kCornerBytes = 20;

float Float(uint32_t at) { return std::bit_cast<float>(R32(at)); }

void AddHalfPixel(uint32_t at) { W32(at, std::bit_cast<uint32_t>(Float(at) + kHalfPixel)); }

}  // namespace

// (command): draws a screen quad
PPC_FUNC(sub_82153EA0) {
    uint32_t corner = uint32_t(ctx.r[3]) + kQuad;
    if (Float(corner) == -kHalfPixel) {
        for (uint32_t i = 0; i < kCorners; i++, corner += kCornerBytes) {
            AddHalfPixel(corner);
            AddHalfPixel(corner + 4);
        }
    }
    __imp__sub_82153EA0(ctx, base);
}
