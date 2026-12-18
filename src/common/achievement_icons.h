// the SPA's achievement pictures as the game's own textures, for its 2D quads
#pragma once
#include <cstdint>

namespace cod3 {

uint32_t AchievementTexture(uint32_t image);  // guest thread: an nglTexture of the picture, 0 when it can't be made

}  // namespace cod3
