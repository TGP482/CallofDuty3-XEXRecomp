// a value on the recomp's pages shown as the game's own bar, guest thread
#pragma once
#include <cstdint>

struct PPCContext;

namespace cod3 {

// the names of a bar's pictures on the page's panel
struct SliderParts {
    const char* edge;
    const char* track;
    const char* fill;
};

void PlaceSlider(PPCContext& ctx, uint32_t panel, const SliderParts& parts, double y, int percent);
void HideSlider(PPCContext& ctx, uint32_t panel);

// each frame: where the mouse holds the panel's bar, in percent, below 0 while it does not
int DraggedSlider(uint32_t panel);

}  // namespace cod3
