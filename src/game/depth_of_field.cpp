// Depth of Field. Off, nothing blurs past the focus while aiming down the sights or in cutscenes.
#include "common/settings.h"
#include "xdk/hle.h"

using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(__imp__sub_82551DB8);

namespace {

constexpr uint32_t kDepthOfField = 0x82A2ABA0;  // its settings, null for none
constexpr uint32_t kOn = 12;  // the level's draw (82430210) blurs while it is set

}  // namespace

// sets the frame's depth of field, from the aim or the cutscene
PPC_FUNC(sub_82551DB8) {
    __imp__sub_82551DB8(ctx, base);
    uint32_t settings = R32(kDepthOfField);
    if (!cod3::Get().depth_of_field && settings) W32(settings + kOn, 0);
}
