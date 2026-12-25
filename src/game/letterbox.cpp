// The black bars over cutscenes, two pictures the level scripts put on the HUD.
#include "common/aspect.h"
#include "common/settings.h"
#include "xdk/hle.h"

using kernel::R32;

PPC_EXTERN_FUNC(__imp__sub_8243C960);

namespace {

// a HUD element
constexpr uint32_t kWidth = 0x30;
constexpr uint32_t kHeight = 0x34;

constexpr uint32_t kScreenWidth = 640;
constexpr uint32_t kBarHeight = 60;  // at most, they slide in; the scripts' fades are as high as the screen

}  // namespace

// (HUD element, its place): draws its picture
PPC_FUNC(sub_8243C960) {
    uint32_t element = uint32_t(ctx.r[3]);
    bool bar = R32(element + kWidth) >= kScreenWidth && R32(element + kHeight) <= kBarHeight;
    if (bar && !cod3::Get().letterbox) return;
    cod3::FitLevel(true);
    __imp__sub_8243C960(ctx, base);
    cod3::FitLevel(false);
}
