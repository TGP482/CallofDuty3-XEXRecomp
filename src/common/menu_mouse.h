// the mouse in the game's menus
#pragma once
#include <cstdint>

struct PPCContext;

namespace cod3 {

// a text as the game draws it: font, characters, its top left corner on the 640x480 screen and its scale
struct DrawnText {
    uint32_t font;
    uint32_t characters;
    double x, y;
    double scale_x, scale_y;
};
void NoteMenuText(PPCContext& ctx, const DrawnText& text);  // guest thread, every text

bool MenuRowsShown();  // rows the mouse works are on screen; any thread

}  // namespace cod3
