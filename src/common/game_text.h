// small text in the game's own font, over everything on screen
#pragma once
#include <cstdint>

struct PPCContext;

namespace cod3 {

inline constexpr double kTextMargin = 8;
inline constexpr uint32_t kFontHeight = 28;  // a font's, in texels

struct TextSize {
    double width;
    double height;
};
TextSize MeasureText(PPCContext& ctx, uint32_t font, uint32_t characters, double x_scale, double y_scale);

// characters in guest memory, kept until the frame is shown; the top left corner on the 640x480 screen
void AddGameText(PPCContext& ctx, uint32_t characters, double x, double y);

// the same at (size) high in an ARGB colour, the lowest z drawn last
void AddGameText(PPCContext& ctx, uint32_t characters, double x, double y, double size, uint32_t colour, double z);
double GameTextWidth(PPCContext& ctx, uint32_t characters, double size);  // as drawn, 0 without the font

}  // namespace cod3
