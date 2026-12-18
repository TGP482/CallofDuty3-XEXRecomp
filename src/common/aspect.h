// the frame at the output's shape: the world widens with it, the game's 640x480 screen is drawn narrower to keep its
// shapes, the HUD by the frame's sides in play and everything else about its centre
#pragma once
#include <cstdint>

struct PPCContext;

namespace cod3 {

float GameAspect();  // any thread: the console's, 16:9 or 4:3
float FrameAspect();  // any thread: the output's, never narrower than the game's
double FitScale();  // guest thread: GameAspect over FrameAspect

void FitQuad(uint32_t quad);  // guest thread: nglListAddQuad's corners
void FitText(PPCContext& ctx);  // guest thread: nglListAddString's x and x scale

}  // namespace cod3
