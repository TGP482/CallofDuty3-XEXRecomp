// achievements unlocked in play, shown one at a time at the top of the screen with picture and description
#pragma once

#include <cstdint>
#include <vector>

#include "xam/xam.h"

struct PPCContext;

namespace cod3 {

// on the 640x480 screen
struct ScreenBox {
    double x;
    double y;
    double width;
    double height;
};

// the title's, worded in the game's language, in UTF-8 and in its texts' Latin-1
std::vector<xam::Achievement> PanelAchievements();
std::vector<xam::Achievement> GameAchievements();
// for the lists: the earned ones first, multiplayer's ranked matches left off
void ArrangeAchievements(std::vector<xam::Achievement>& list);

void DrawAchievementPopup(PPCContext& ctx);  // nglPresent's, before it sorts the frame

// an achievement's picture over the box in an ARGB colour, the lowest z drawn last; nothing when it can't be made
void AddAchievementPicture(PPCContext& ctx, uint32_t image, const ScreenBox& box, uint32_t colour, double z);

}  // namespace cod3
