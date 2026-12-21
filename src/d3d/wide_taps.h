// Glows and blurs at render scales above 1. A pass that reads an upscaled colour resolve into a smaller target, or
// blurs what such a pass drew, has its taps widened over the title's texels (DrawConstants::wide_ps and blur_ps), so
// the blur keeps its width and shows no copies. For every renderer
#pragma once
#include <algorithm>
#include <cstdint>

#include "gpu/shaders.h"

namespace gpu {

// a draw's pixel textures that are colour resolves past scale 1, a bit each
struct ScreenReads {
    uint32_t slots = 0;
    uint32_t soft = 0;   // of slots, those drawn only by passes that shrank or blurred one: a glow's level
    uint32_t width = 0;  // the largest of slots as fetched, title texels
    uint32_t height = 0;
    uint32_t soft_width = 0;  // the largest of soft
    uint32_t soft_height = 0;
};

inline void NoteScreen(ScreenReads& r, uint32_t slot, uint32_t width, uint32_t height, bool soft) {
    r.slots |= 1u << slot;
    r.width = std::max(r.width, width);
    r.height = std::max(r.height, height);
    if (!soft) return;
    r.soft |= 1u << slot;
    r.soft_width = std::max(r.soft_width, width);
    r.soft_height = std::max(r.soft_height, height);
}

// a draw into w by h title pixels: point the point filtered slots, scale host texels per title texel, taps the slots
// its shader fetches more than once. True when the draw shrinks or blurs, so what it draws is soft too
inline bool WidenTaps(const ScreenReads& r, uint32_t point, float scale, uint32_t taps, uint32_t w, uint32_t h,
                      DrawConstants& c) {
    c.wide_ps = r.slots & ~point;
    c.wide_scale = scale;
    c.blur_ps = c.wide_ps & r.soft & taps;
    bool shrinks = c.wide_ps && (r.width > w || r.height > h);
    bool grows = w > r.soft_width && h > r.soft_height;
    return shrinks || (c.blur_ps && !grows);
}

}  // namespace gpu
