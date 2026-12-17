#include "common/game_text.h"

#include "xdk/hle.h"

using kernel::CallGuest;

namespace {

constexpr uint32_t kGameFont = 0x824CEB20;
constexpr uint32_t kAddString = 0x82134F70;  // (font, text, x, y, z, colour, x scale, y scale)
constexpr uint32_t kFontHeight = 28;

constexpr double kSize = 15;
constexpr double kFront = -9999;

void AddText(PPCContext& ctx, uint32_t font, uint32_t text, double x, double y, double z, uint32_t colour) {
    double scale = kSize / kernel::R32(font + kFontHeight);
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
    uint32_t font = uint32_t(CallGuest(ctx, kGameFont, {}));
    if (!font || !kernel::R32(font + kFontHeight)) return;
    AddText(ctx, font, characters, x + 1, y + 1, kFront + 1, 0xFF000000);
    AddText(ctx, font, characters, x, y, kFront, 0xFFFFFFFF);
}
