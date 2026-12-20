// texts the PC HUD draws smaller are scaled in their own layout, so the button pictures in them keep their size
#pragma once
#include <cstdint>

struct PPCContext;

namespace cod3 {

void ApplyHudTextScale(uint32_t text);  // guest thread, as a text is set (hud.cpp)
bool SetTextAgain(PPCContext& ctx, uint32_t text);  // lays the last text set on it out again (live_prompts.cpp)

// the title screen's text naming Enter in place of START while the keyboard is in use (live_prompts.cpp)
uint32_t KeyboardTitleText(uint32_t characters);

}  // namespace cod3
