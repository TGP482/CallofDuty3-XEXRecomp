// Depth of Field. Off, nothing blurs past the focus while aiming down the sights or in cutscenes.
#include "common/image.h"
#include "common/settings.h"
#include "xdk/hle.h"

using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_SetDepthOfField));

namespace {

using cod3::ByImage;

constexpr uint32_t kDepthOfField = ByImage(0x82A2ABA0, 0x82BCC870);  // its settings, null for none
constexpr uint32_t kOn = 12;  // the level's draw (82430210) blurs while it is set

}  // namespace

// sets the frame's depth of field, from the aim or the cutscene
PPC_FUNC(GUEST(Game_SetDepthOfField)) {
    GUEST_ORIG(Game_SetDepthOfField)(ctx, base);
    uint32_t settings = R32(kDepthOfField);
    if (cod3::Get().depth_of_field_strength == 0 && settings) W32(settings + kOn, 0);
}
