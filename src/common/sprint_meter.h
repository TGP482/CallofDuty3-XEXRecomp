// SPRINT's meter, as in multiplayer: the stance figure fills with the sprint left
#pragma once
#include <cstdint>

struct PPCContext;

namespace cod3 {

void DrawStance(PPCContext& ctx, uint8_t* base);  // the stance widget's draw, the meter over it (game/sprint_meter.cpp)
void ClipQuad(uint32_t quad);  // nglListAddQuad's corners, cut down to the sprint left while the meter draws

}  // namespace cod3
