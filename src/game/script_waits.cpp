// Level scripts that wait or count in frames, over in no time at high frame rates. Here such a frame lasts a 60th of
// a second, as on the console.
#include <algorithm>
#include <iterator>

#include "xdk/hle.h"

PPC_EXTERN_FUNC(__imp__sub_824A55E8);  // (seconds) the same wait by time
PPC_EXTERN_FUNC(__imp__sub_824A56B8);

namespace {

// loops that wait a frame at a time and count them, by where each goes on after its wait
constexpr uint32_t kCountingLoops[] = {
    0x89034BA8,  // island, 150 frames
    0x8905DA9C,  // stbert, gives up after 300
    0x8905F1FC,  // stbert, gives up after 300
    0x89054C80,  // saint_lo, every 140
    0x8903E6F8,  // saint_lo, as many as it is given
    0x890654FC,  // hostage, 20 tries
};
constexpr uint32_t kReturnAddress = 0x58;  // on the stack, saved by the level's wait function
constexpr double kFrame = 1.0 / 60.0;
constexpr double kEarly = 0.002;  // frames are whole ms, so one may last 16

bool CountsFrames(uint32_t script) {
    return std::find(std::begin(kCountingLoops), std::end(kCountingLoops), script) != std::end(kCountingLoops);
}

}  // namespace

// (frames): ends the script's turn. None or one is the next frame drawn, which scripts that move things need
PPC_FUNC(sub_824A56B8) {
    int frames = int(ctx.r[3]);
    if (frames < 2 && !CountsFrames(kernel::R32(uint32_t(ctx.r[1]) + kReturnAddress))) {
        return __imp__sub_824A56B8(ctx, base);
    }
    ctx.f[1] = std::max(frames, 1) * kFrame - kEarly;
    __imp__sub_824A55E8(ctx, base);
}
