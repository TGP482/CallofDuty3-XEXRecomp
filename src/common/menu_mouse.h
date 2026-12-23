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

// around a text's draw, multiplayer's rows are found by their texts
struct RowTextScope {
    explicit RowTextScope(uint32_t text);
    ~RowTextScope();
    uint32_t before;
};

// the row or dialog text being drawn, 0 for none; first while none of its text is drawn yet
uint32_t DrawingRow(bool& first);

// a row's text as last drawn, its left and right on the 640x480 screen; false when it was not drawn lately
bool RowTextSpan(uint32_t row, float& left, float& right);

bool MenuRowsShown();  // rows the mouse works are on screen; any thread

}  // namespace cod3
