#include "common/game_text.h"

#include "common/image.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::CallGuest;

namespace {

using cod3::ByImage;

constexpr uint32_t kGameFont = ByImage(0x824CEB20, 0x824EAE20);
// (font, text, x, y, z, colour, x scale, y scale)
constexpr uint32_t kAddString = ByImage(0x82134F70, 0x8214CE30);
// (font, characters, width out, height out, x scale, y scale)
constexpr uint32_t kMeasure = ByImage(0x82134B90, 0x8214CA50);
constexpr uint32_t kFontHeight = 28;

constexpr double kSize = 15;
constexpr double kFront = -9999;

// the game's font, 0 while it has none
uint32_t Font(PPCContext& ctx) {
    uint32_t font = uint32_t(CallGuest(ctx, kGameFont, {}));
    return font && kernel::R32(font + kFontHeight) ? font : 0;
}

double Scale(uint32_t font, double size) { return size / kernel::R32(font + kFontHeight); }

void AddText(PPCContext& ctx, uint32_t font, uint32_t text, double x, double y, double z, uint32_t colour,
             double size = kSize) {
    double scale = Scale(font, size);
    ctx.f[1] = x;
    ctx.f[2] = y;
    ctx.f[3] = z;
    ctx.f[4] = scale;
    ctx.f[5] = scale;
    // a float uses up an integer register too
    CallGuest(ctx, kAddString, {font, text, 0, 0, 0, colour});
}

}  // namespace

void cod3::AddGameText(PPCContext& ctx, uint32_t characters, double x, double y) {
    uint32_t font = Font(ctx);
    if (!font) return;
    AddText(ctx, font, characters, x + 1, y + 1, kFront + 1, 0xFF000000);
    AddText(ctx, font, characters, x, y, kFront, 0xFFFFFFFF);
}

void cod3::AddGameText(PPCContext& ctx, uint32_t characters, double x, double y, double size, uint32_t colour,
                       double z) {
    if (uint32_t font = Font(ctx)) AddText(ctx, font, characters, x, y, z, colour, size);
}

double cod3::GameTextWidth(PPCContext& ctx, uint32_t characters, double size) {
    static const uint32_t out = mem::AllocSystem(8);
    uint32_t font = Font(ctx);
    if (!font || !out) return 0;
    double scale = Scale(font, size);
    ctx.f[1] = scale;
    ctx.f[2] = scale;
    CallGuest(ctx, kMeasure, {font, characters, out, out + 4});
    return double(kernel::R32(out));
}
