// rows the game's menus lack, copied from a panel's last row, guest thread
#pragma once
#include <algorithm>
#include <cstdint>

#include "kernel/memory.h"
#include "xdk/hle.h"

struct PPCContext;

namespace cod3 {

// a row's text and its pictures, 0 for none
struct PanelRow {
    uint32_t text = 0;
    uint32_t pictures[2] = {};
};

uint32_t FindPanelText(PPCContext& ctx, uint32_t panel, const char* name);
uint32_t FindPanelPicture(PPCContext& ctx, uint32_t panel, const char* name);
PanelRow FindPanelRow(PPCContext& ctx, uint32_t panel, const char* text, const char* picture,
                      const char* second = nullptr);

bool OnPanel(uint32_t panel, uint32_t picture);

double TextY(PPCContext& ctx, uint32_t text);
void LowerText(PPCContext& ctx, uint32_t text, double by);
void LowerPicture(PPCContext& ctx, uint32_t picture, double by);

// a panel picture's quads
inline constexpr uint32_t kVertexColour = 16;
inline constexpr uint32_t kPictureQuads = 0x20;
inline uint32_t QuadCount(uint32_t picture) { return kernel::R32(picture + 0x28); }
// of four, its x, y, u, v and colour
inline uint32_t QuadVertex(uint32_t picture, uint32_t quad, uint32_t vertex) {
    constexpr uint32_t kVertices = 0x10;
    constexpr uint32_t kVertexBytes = 20;
    return kernel::R32(kernel::R32(picture + kPictureQuads) + quad * 4) + kVertices + vertex * kVertexBytes;
}
struct Bounds {
    float left, top, right, bottom;
};
inline Bounds QuadBounds(uint32_t picture, uint32_t quad) {
    uint32_t first = QuadVertex(picture, quad, 0);
    Bounds out{GF(first), GF(first + 4), GF(first), GF(first + 4)};
    for (uint32_t v = 1; v < 4; v++) {
        uint32_t at = QuadVertex(picture, quad, v);
        out.left = std::min(out.left, GF(at));
        out.top = std::min(out.top, GF(at + 4));
        out.right = std::max(out.right, GF(at));
        out.bottom = std::max(out.bottom, GF(at + 4));
    }
    return out;
}

// a copy of a panel's picture in the same place, drawn after the panel's own; 0 when it can't be made
uint32_t CopyPanelPicture(PPCContext& ctx, uint32_t panel, uint32_t from);

// the menu's rows replaced by count empty ones, from its constructor before it makes them
void MakeRoom(PPCContext& ctx, uint32_t menu, int count);
uint32_t SwapRows(PPCContext& ctx, uint32_t menu, int count);  // the same, its own array is kept and returned

// a menu of count empty rows in the other one's system
uint32_t MakeRowsMenu(PPCContext& ctx, uint32_t beside, int count, uint32_t style);
void DeleteRowsMenu(PPCContext& ctx, uint32_t menu);

// a copy of last a row lower, each part as far below it as it is below above
PanelRow CopyRowBelow(PPCContext& ctx, uint32_t panel, const PanelRow& last, const PanelRow& above);
// the same as the menu's row index, labelled
PanelRow AddRowBelow(PPCContext& ctx, uint32_t menu, uint32_t panel, const PanelRow& last, const PanelRow& above,
                     uint32_t index, const char* label);

}  // namespace cod3
