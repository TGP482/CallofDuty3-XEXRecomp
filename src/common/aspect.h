// the frame at the output's shape. The view follows it, and the game's 640x480 screen is drawn narrower or wider so
// nothing stretches: the HUD by the frame's sides in play, everything else about its centre
#pragma once
#include <cstdint>

struct PPCContext;

namespace cod3 {

// nglListAddQuad's quad: four corners of x, y, u, v, colour
inline constexpr uint32_t kCorners = 4;
inline constexpr uint32_t kCornerBytes = 20;

float GameAspect();  // any thread: the console's, 16:9 or 4:3, as the game draws its view for
float FrameAspect();  // any thread: the output's, 4:3 at the narrowest
double FitScale();  // guest thread: GameAspect over FrameAspect, above 1 on a narrower frame

void FitWidget(bool drawing);  // guest thread: a HUD widget draws, its pictures lie along no side of the screen
void FitInWorld(bool drawing);  // guest thread: pictures over places in the world draw, each keeps its middle
void FitLevel(bool drawing);  // guest thread: laid out as in play, also under a menu
void FitQuad(uint32_t quad);  // guest thread: nglListAddQuad's corners
void FitText(PPCContext& ctx);  // guest thread: nglListAddString's x and x scale

}  // namespace cod3
