// The game draws 1040x624 and leaves the console to stretch it over the screen, which softens the picture like
// antialiasing does. It knows 1280x720 too, which fills the screen pixel for pixel.
#include "xdk/hle.h"

PPC_EXTERN_FUNC(__imp__sub_8212FDB8);

namespace {

constexpr uint32_t k1040x624 = 5;
constexpr uint32_t k1280x720 = 6;

}  // namespace

// (modes, count): picks the mode the game draws at
PPC_FUNC(sub_8212FDB8) {
    uint32_t modes = uint32_t(ctx.r[3]);
    if (kernel::R32(modes) == k1040x624) kernel::W32(modes, k1280x720);
    __imp__sub_8212FDB8(ctx, base);
}
