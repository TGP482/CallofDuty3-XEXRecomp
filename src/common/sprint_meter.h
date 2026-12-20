// SPRINT's meter, as in multiplayer: the stance figure fills with the sprint left
#pragma once
#include <cstdint>

struct PPCContext;

namespace cod3 {

// the stance widget's draw, the meter over it (game/sprint_meter.cpp); multiplayer's own (mp/image.cpp)
void DrawStance(PPCContext& ctx, uint8_t* base);
void ClipQuad(uint32_t quad);  // nglListAddQuad's corners, cut down to the sprint left while the meter draws

}  // namespace cod3
