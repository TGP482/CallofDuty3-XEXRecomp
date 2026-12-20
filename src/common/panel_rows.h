// rows the game's menus lack, copied from a panel's last row, guest thread
#pragma once
#include <cstdint>

struct PPCContext;

namespace cod3 {

// a row's text and its pictures, 0 for none
struct PanelRow {
    uint32_t text = 0;
    uint32_t pictures[2] = {};
};

uint32_t FindPanelText(PPCContext& ctx, uint32_t panel, const char* name);
uint32_t FindPanelPicture(PPCContext& ctx, uint32_t panel, const char* name);

// the menu's rows replaced by count empty ones, from its constructor before it makes them
void MakeRoom(PPCContext& ctx, uint32_t menu, int count);

// a copy of last a row lower, each part as far below it as it is below above; the menu's row index, labelled
PanelRow AddRowBelow(PPCContext& ctx, uint32_t menu, uint32_t panel, const PanelRow& last, const PanelRow& above,
                     uint32_t index, const char* label);

}  // namespace cod3
