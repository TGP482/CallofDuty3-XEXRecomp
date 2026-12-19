// The right stick turns as fast up and down as it does sideways. The console halves the vertical turn after the stick
// is read, and starts its vertical slider higher than the horizontal one.
#include "xdk/hle.h"

using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(__imp__sub_824D9C50);

namespace {

// options
constexpr uint32_t kHorizontalSensitivity = 0x44;
constexpr uint32_t kVerticalSensitivity = 0x48;

}  // namespace

// after 82510164 in the stick look 8250FF48: f29 is the vertical turn, just multiplied by 0.5
void FullVerticalTurn(PPCContext& ctx, uint8_t*) { ctx.f[29] *= 2.0; }

// (options): the profile's defaults, horizontal 24 and vertical 32
PPC_FUNC(sub_824D9C50) {
    uint32_t options = uint32_t(ctx.r[3]);
    __imp__sub_824D9C50(ctx, base);
    W32(options + kVerticalSensitivity, R32(options + kHorizontalSensitivity));
}
