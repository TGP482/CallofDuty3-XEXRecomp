// The right stick turns as fast up and down as it does sideways. The console halves the vertical turn after the stick
// is read, and starts its vertical slider higher than the horizontal one. Its acceleration can be turned off.
#include "common/image.h"
#include "common/settings.h"
#include "xdk/hle.h"

using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_ProfileDefaults));

namespace {

// options
constexpr uint32_t kHorizontalSensitivity = 0x44;
constexpr uint32_t kVerticalSensitivity = 0x48;

}  // namespace

// after the stick look's multiply by 0.5 (82510164, 8252B794): the vertical turn, in f29 or f30
void FullVerticalTurn(PPCContext& ctx, uint8_t*) { ctx.f[cod3::kMultiplayer ? 30 : 29] *= 2.0; }

// before the turn speeds up sideways at full tilt, or eases in down the sights; true skips both
bool SkipLookAcceleration(PPCContext&, uint8_t*) { return !cod3::Get().look_acceleration; }

// (options): the profile's defaults, horizontal 24 and vertical 32
PPC_FUNC(GUEST(Game_ProfileDefaults)) {
    uint32_t options = uint32_t(ctx.r[3]);
    GUEST_ORIG(Game_ProfileDefaults)(ctx, base);
    W32(options + kVerticalSensitivity, R32(options + kHorizontalSensitivity));
}
