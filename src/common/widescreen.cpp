// Keeps the crosshair's and the text's proportions on a wide screen. hud.cpp narrows the text as it is drawn.
#include <bit>

#include "common/aspect.h"
#include "common/image.h"
#include "common/settings.h"
#include "common/sprint_meter.h"
#include "common/widescreen.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(GUEST_ORIG(Game_AddQuad));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_StringSize));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_CrosshairMarks));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_WeaponSway));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_HitIndicator));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_Scope));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_CrosshairSides));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_Crosshair));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_LinePiece));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_TextWidth));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_LayOutLines));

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

// single player keeps a flag, multiplayer a dvar
constexpr uint32_t kBinocularFlags = 0x82A578F4;
constexpr uint32_t kBinocularsUp = 2;
constexpr uint32_t kBinocularDvar = 0x82B53DFC;
constexpr uint32_t kDvarValue = 0x20;

bool BinocularsUp() {
    if (kMultiplayer) return kernel::R32(kernel::R32(kBinocularDvar) + kDvarValue);
    return kernel::R32(kBinocularFlags) & kBinocularsUp;
}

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

// a side on the screen's left or top edge runs through the first pixels' centres, which the console covers whole and
// host antialiasing only by half, so it goes a unit past the edge
void PastEdges(uint32_t quad) {
    for (uint32_t i = 0; i < 4; i++) {
        uint32_t x = quad + i * kCornerBytes;
        uint32_t y = x + 4;
        if (GF(x) == 0.0f) W32(x, std::bit_cast<uint32_t>(-1.0f));
        if (GF(y) == 0.0f) W32(y, std::bit_cast<uint32_t>(-1.0f));
    }
}

}  // namespace

void cod3::LayOutLines(PPCFunc* lay_out, PPCContext& ctx, uint8_t* base) {
    g_lines_ratio = DrawnRatio(uint32_t(ctx.r[3]));
    lay_out(ctx, base);
    g_lines_ratio = 0;
}

// nglListAddQuad (quad)
PPC_FUNC(GUEST(Game_AddQuad)) {
    ClipQuad(uint32_t(ctx.r[3]));
    if (g_around != Around::Nothing) NarrowPicture(uint32_t(ctx.r[3]));
    FitQuad(uint32_t(ctx.r[3]));
    PastEdges(uint32_t(ctx.r[3]));
    GUEST_ORIG(Game_AddQuad)(ctx, base);
}

// the crosshair of any weapon
PPC_FUNC(GUEST(Game_Crosshair)) { DrawAround(Around::Themselves, GUEST_ORIG(Game_Crosshair), ctx, base); }

// its four sides, which spread from the centre; the game moves them for a wide screen but leaves them stretched
PPC_FUNC(GUEST(Game_CrosshairSides)) {
    uint32_t widescreen = kernel::R32(kWidescreen);
    W32(kWidescreen, 0);
    DrawAround(Around::ScreenCentre, GUEST_ORIG(Game_CrosshairSides), ctx, base);
    W32(kWidescreen, widescreen);
}

// scopes, which the game narrows itself, also from within the sides
PPC_FUNC(GUEST(Game_Scope)) {
    uint32_t widescreen = kernel::R32(kWidescreen);
    W32(kWidescreen, g_narrow < 1);
    DrawAround(Around::Nothing, GUEST_ORIG(Game_Scope), ctx, base);
    W32(kWidescreen, widescreen);
}

// four marks at 45 degrees
PPC_FUNC(GUEST(Game_CrosshairMarks)) { DrawAround(Around::ScreenCentre, GUEST_ORIG(Game_CrosshairMarks), ctx, base); }

#if HAS_Game_AimMark
PPC_EXTERN_FUNC(GUEST_ORIG(Game_AimMark));

// a mark in the middle while aiming, single player's
PPC_FUNC(GUEST(Game_AimMark)) { DrawAround(Around::Themselves, GUEST_ORIG(Game_AimMark), ctx, base); }
#endif

// where damage came from, around the crosshair
PPC_FUNC(GUEST(Game_HitIndicator)) {
    if (Get().hit_indicator) DrawAround(Around::ScreenCentre, GUEST_ORIG(Game_HitIndicator), ctx, base);
}

// (out x, out y): how far the weapon's sway is off the middle; binoculars stay there, as in Call of Duty 2
PPC_FUNC(GUEST(Game_WeaponSway)) {
    uint32_t x = uint32_t(ctx.r[3]);
    uint32_t y = uint32_t(ctx.r[4]);
    GUEST_ORIG(Game_WeaponSway)(ctx, base);
    if (!BinocularsUp()) return;
    W32(x, 0);
    W32(y, 0);
}

// nglGetStringDimensions (font, text, out width, out height, x scale, y scale)
PPC_FUNC(GUEST(Game_StringSize)) {
    ctx.f[1] = g_text_ratio ? ctx.f[1] * g_text_ratio : NarrowText(ctx.f[1], ctx.f[2]);
    GUEST_ORIG(Game_StringSize)(ctx, base);
}

// (FEText): its width, measured with the x scale for both
PPC_FUNC(GUEST(Game_TextWidth)) {
    g_text_ratio = DrawnRatio(uint32_t(ctx.r[3]));
    GUEST_ORIG(Game_TextWidth)(ctx, base);
    g_text_ratio = 0;
}

// (text, _, font, scale): a piece of a line, measured with the x scale for both
PPC_FUNC(GUEST(Game_LinePiece)) {
    g_text_ratio = g_lines_ratio;
    GUEST_ORIG(Game_LinePiece)(ctx, base);
    g_text_ratio = 0;
}

// (text, characters, width, _): breaks them into lines
PPC_FUNC(GUEST(Game_LayOutLines)) { LayOutLines(GUEST_ORIG(Game_LayOutLines), ctx, base); }
