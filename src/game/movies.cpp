// Movies keep their shape on an output that isn't 16:9.
#include "common/aspect.h"
#include "common/guest_float.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(__imp__sub_821CC958);

namespace {

constexpr uint32_t kPixelShape = 0x8C;  // a pixel's width over its height, worked out for a 16:9 screen

}  // namespace

// (XMedia's video renderer): fits the movie into the screen, once as it opens
PPC_FUNC(sub_821CC958) {
    uint32_t shape = uint32_t(ctx.r[3]) + kPixelShape;
    float pixel = GF(shape);
    cod3::StoreFloat(shape, pixel * cod3::FrameAspect() / cod3::GameAspect());
    __imp__sub_821CC958(ctx, base);
    cod3::StoreFloat(shape, pixel);
}
