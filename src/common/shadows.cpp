// Shadows. Off, models cast none, as in Call of Duty 2. The shadows baked into the lightmaps stay.
#include "common/image.h"
#include "common/settings.h"
#include "xdk/hle.h"

using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_MaterialLights));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_DrawLevel));

namespace {

using cod3::ByImage;

constexpr uint32_t kTestShadow = ByImage(0x82A11C4C, 0x82BA342C);  // dvar pointer, r_testshadow
constexpr uint32_t kDvarValue = 0x20;
constexpr uint32_t kShadowLight = ByImage(0x82911238, 0x82A8E148);  // the last one seen, which holds the shadow map

}  // namespace

// draws the level
PPC_FUNC(GUEST(Game_DrawLevel)) {
    W32(R32(kTestShadow) + kDvarValue, cod3::Get().shadows);
    GUEST_ORIG(Game_DrawLevel)(ctx, base);
}

// picks a material's lights. Without a new shadow light the old one would stay, with its last shadows
PPC_FUNC(GUEST(Game_MaterialLights)) {
    if (!cod3::Get().shadows) W32(kShadowLight, 0);
    GUEST_ORIG(Game_MaterialLights)(ctx, base);
}
