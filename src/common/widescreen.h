// widescreen stretches the game's 640x480 screen sideways, so a shape is drawn narrower to keep its proportions
#pragma once

#include <algorithm>

#include "common/image.h"
#include "common/play.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace cod3 {

inline constexpr uint32_t kWidescreen = ByImage(0x82A0DEDC, 0x82B9F0DC);

// FEText
inline constexpr uint32_t kTextScaleX = 56;
inline constexpr uint32_t kTextScaleY = 60;

// how much narrower
inline double Narrow() { return kernel::R32(kWidescreen) ? 0.75 : 1; }

// text's x scale; some of the game's text is narrowed already, twice in a split screen
inline double NarrowText(double x_scale, double y_scale) {
    if (SplitView()) x_scale /= Narrow();
    return std::min(x_scale, y_scale * Narrow());
}

// runs a function that lays out the lines of the text in r3, measured as narrow as they are drawn
void LayOutLines(PPCFunc* lay_out, PPCContext& ctx, uint8_t* base);

}  // namespace cod3
