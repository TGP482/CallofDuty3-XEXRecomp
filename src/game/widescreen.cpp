// Keeps the crosshair's and the text's proportions on a wide screen. hud.cpp narrows the text as it is drawn.
#include <bit>

#include "common/aspect.h"
#include "common/settings.h"
#include "common/sprint_meter.h"
#include "common/widescreen.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(__imp__sub_8212AC58);
PPC_EXTERN_FUNC(__imp__sub_82134B90);
PPC_EXTERN_FUNC(__imp__sub_82431BD8);
PPC_EXTERN_FUNC(__imp__sub_8243D390);
PPC_EXTERN_FUNC(__imp__sub_8243FD70);
PPC_EXTERN_FUNC(__imp__sub_8243FF80);
PPC_EXTERN_FUNC(__imp__sub_82440128);
PPC_EXTERN_FUNC(__imp__sub_82442BB0);
PPC_EXTERN_FUNC(__imp__sub_824447C8);
PPC_EXTERN_FUNC(__imp__sub_824BEEF8);
PPC_EXTERN_FUNC(__imp__sub_824CFBE8);
PPC_EXTERN_FUNC(__imp__sub_824DD290);

namespace {

using namespace cod3;
using kernel::W32;

constexpr uint32_t kCornerBytes = 20;
constexpr float kScreenCentre = 320;

// FEText
constexpr uint32_t kTextScaleX = 56;
constexpr uint32_t kTextScaleY = 60;

// what the pictures being drawn are narrowed around
enum class Around { Nothing, Themselves, ScreenCentre };
Around g_around = Around::Nothing;
float g_narrow = 1;

constexpr uint32_t kBinocularFlags = 0x82A578F4;
constexpr uint32_t kBinocularsUp = 2;

// the x scale a text is drawn at over the x scale it is measured with, 0 outside a text's measuring
double g_text_ratio = 0;
double g_lines_ratio = 0;

// a text is measured with its x scale for both and drawn narrowed by hud.cpp; some of the game's are narrowed already
double DrawnRatio(uint32_t text) {
    float x = GF(text + kTextScaleX);
    return x > 0 ? NarrowText(x, GF(text + kTextScaleY)) / x : 1;
}

void DrawAround(Around around, PPCFunc* draw, PPCContext& ctx, uint8_t* base) {
    Around before = g_around;
    if (before == Around::Nothing) g_narrow = float(Narrow());
    g_around = around;
    draw(ctx, base);
    g_around = before;
}

void NarrowPicture(uint32_t quad) {
    float centre = kScreenCentre;
    if (g_around == Around::Themselves) {
        centre = 0;
        for (uint32_t i = 0; i < 4; i++) centre += GF(quad + i * kCornerBytes) / 4;
    }
    for (uint32_t i = 0; i < 4; i++) {
        uint32_t x = quad + i * kCornerBytes;
        W32(x, std::bit_cast<uint32_t>(centre + (GF(x) - centre) * g_narrow));
    }
}

}  // namespace

void cod3::LayOutLines(PPCFunc* lay_out, PPCContext& ctx, uint8_t* base) {
    g_lines_ratio = DrawnRatio(uint32_t(ctx.r[3]));
    lay_out(ctx, base);
    g_lines_ratio = 0;
}

// nglListAddQuad (quad)
PPC_FUNC(sub_8212AC58) {
    ClipQuad(uint32_t(ctx.r[3]));
    if (g_around != Around::Nothing) NarrowPicture(uint32_t(ctx.r[3]));
    FitQuad(uint32_t(ctx.r[3]));
    __imp__sub_8212AC58(ctx, base);
}

// the crosshair of any weapon
PPC_FUNC(sub_824447C8) { DrawAround(Around::Themselves, __imp__sub_824447C8, ctx, base); }

// its four sides, which spread from the centre; the game moves them for a wide screen but leaves them stretched
PPC_FUNC(sub_82442BB0) {
    uint32_t widescreen = kernel::R32(kWidescreen);
    W32(kWidescreen, 0);
    DrawAround(Around::ScreenCentre, __imp__sub_82442BB0, ctx, base);
    W32(kWidescreen, widescreen);
}

// scopes, which the game narrows itself, also from within the sides
PPC_FUNC(sub_82440128) {
    uint32_t widescreen = kernel::R32(kWidescreen);
    W32(kWidescreen, g_narrow < 1);
    DrawAround(Around::Nothing, __imp__sub_82440128, ctx, base);
    W32(kWidescreen, widescreen);
}

// four marks at 45 degrees
PPC_FUNC(sub_82431BD8) { DrawAround(Around::ScreenCentre, __imp__sub_82431BD8, ctx, base); }

// a mark in the middle while aiming
PPC_FUNC(sub_8243FF80) { DrawAround(Around::Themselves, __imp__sub_8243FF80, ctx, base); }

// where damage came from, around the crosshair
PPC_FUNC(sub_8243FD70) {
    if (Get().hit_indicator) DrawAround(Around::ScreenCentre, __imp__sub_8243FD70, ctx, base);
}

// (out x, out y): how far the weapon's sway is off the middle; binoculars stay there, as in Call of Duty 2
PPC_FUNC(sub_8243D390) {
    uint32_t x = uint32_t(ctx.r[3]);
    uint32_t y = uint32_t(ctx.r[4]);
    __imp__sub_8243D390(ctx, base);
    if (!(kernel::R32(kBinocularFlags) & kBinocularsUp)) return;
    W32(x, 0);
    W32(y, 0);
}

// nglGetStringDimensions (font, text, out width, out height, x scale, y scale)
PPC_FUNC(sub_82134B90) {
    ctx.f[1] = g_text_ratio ? ctx.f[1] * g_text_ratio : NarrowText(ctx.f[1], ctx.f[2]);
    __imp__sub_82134B90(ctx, base);
}

// (FEText): its width, measured with the x scale for both
PPC_FUNC(sub_824CFBE8) {
    g_text_ratio = DrawnRatio(uint32_t(ctx.r[3]));
    __imp__sub_824CFBE8(ctx, base);
    g_text_ratio = 0;
}

// (text, _, font, scale): a piece of a line, measured with the x scale for both
PPC_FUNC(sub_824BEEF8) {
    g_text_ratio = g_lines_ratio;
    __imp__sub_824BEEF8(ctx, base);
    g_text_ratio = 0;
}

// (text, characters, width, _): breaks them into lines
PPC_FUNC(sub_824DD290) { LayOutLines(__imp__sub_824DD290, ctx, base); }
