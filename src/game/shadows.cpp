// Shadows. Off, models cast none, as in Call of Duty 2. The shadows baked into the lightmaps stay.
#include "common/settings.h"
#include "xdk/hle.h"

using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(__imp__sub_82142360);
PPC_EXTERN_FUNC(__imp__sub_82430210);

namespace {

constexpr uint32_t kTestShadow = 0x82A11C4C;  // dvar pointer, r_testshadow
constexpr uint32_t kDvarValue = 0x20;
constexpr uint32_t kShadowLight = 0x82911238;  // the last one seen, which holds the shadow map

}  // namespace

// draws the level
PPC_FUNC(sub_82430210) {
    W32(R32(kTestShadow) + kDvarValue, cod3::Get().shadows);
    __imp__sub_82430210(ctx, base);
}

// picks a material's lights. Without a new shadow light the old one would stay, with its last shadows
PPC_FUNC(sub_82142360) {
    if (!cod3::Get().shadows) W32(kShadowLight, 0);
    __imp__sub_82142360(ctx, base);
}
