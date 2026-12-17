// small text in the game's own font, over everything on screen
#pragma once
#include <cstdint>

struct PPCContext;

namespace cod3 {

inline constexpr double kTextMargin = 8;

// characters in guest memory, kept until the frame is shown; the top left corner on the 640x480 screen
void AddGameText(PPCContext& ctx, uint32_t characters, double x, double y);

}  // namespace cod3
