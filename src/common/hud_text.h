// texts the PC HUD draws smaller are scaled in their own layout, so the button pictures in them keep their size
#pragma once
#include <cstdint>

struct PPCContext;

namespace cod3 {

void ApplyHudTextScale(uint32_t text);  // guest thread, as a text is set (game/hud.cpp)
bool SetTextAgain(PPCContext& ctx, uint32_t text);  // lays the last text set on it out again (game/live_prompts.cpp)

}  // namespace cod3
