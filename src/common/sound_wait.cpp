// A new sound that finds every voice taken tries again each frame and is dropped after ten, which at high frame rates
// is over in no time. Only frames of the console's 60 a second count here.
#include "common/image.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using cod3::ByImage;

namespace {

// milliseconds of this sound update and the one before
constexpr uint32_t kNow = ByImage(0x8290CA30, 0x82A898BC);
constexpr uint32_t kBefore = ByImage(0x8290CA2C, 0x82A898B8);
constexpr uint32_t kFrameTime = 16;

uint64_t ConsoleFrame(uint32_t ms) { return uint64_t(ms) * 60 / 1000; }

}  // namespace

// before the wait goes up by one (82116674, 82128474), in r11
void HoldSoundWait(PPCContext& ctx, uint8_t*) {
    uint32_t now = kernel::R32(kNow);
    uint32_t before = kernel::R32(kBefore);
    if (now - before < kFrameTime && ConsoleFrame(now) == ConsoleFrame(before)) ctx.r[11]--;
}
