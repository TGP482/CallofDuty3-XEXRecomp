// The draw distance option for the world's own models; fov.cpp has the other ones' scale.
#include "common/settings.h"
#include "xdk/hle.h"

using kernel::R32;

PPC_EXTERN_FUNC(__imp__sub_8214C708);

namespace {

// Mesh: simpler ones, each with the distance it starts at
constexpr uint32_t kDetailCount = 20;
constexpr uint32_t kDetails = 24;
constexpr uint32_t kDetailBytes = 8;
constexpr uint32_t kFixedDetail = 0x80;  // the caller picks

constexpr uint32_t kView = 0x8290E9A4;
constexpr uint32_t kToView = 368;  // matrix, rows of four floats

float Depth(uint32_t point) {
    uint32_t row = R32(kView) + kToView + 8;
    return GF(point) * GF(row) + GF(point + 4) * GF(row + 16) + GF(point + 8) * GF(row + 32) + GF(row + 48);
}

}  // namespace

// (mesh, flags, _, centre): the mesh to draw that far away
PPC_FUNC(sub_8214C708) {
    float scale = float(cod3::Get().draw_distance);
    if (scale == 1 || uint32_t(ctx.r[4]) & kFixedDetail) return __imp__sub_8214C708(ctx, base);
    uint32_t mesh = uint32_t(ctx.r[3]);
    float depth = Depth(uint32_t(ctx.r[6])) / scale;
    uint32_t details = R32(mesh + kDetails);
    for (uint32_t i = R32(mesh + kDetailCount); i-- > 0;) {
        uint32_t detail = details + i * kDetailBytes;
        if (depth <= GF(detail + 4)) continue;
        if (uint32_t simpler = R32(detail)) ctx.r[3] = simpler;
        return;
    }
}
