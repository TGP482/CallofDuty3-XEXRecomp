#include "common/aspect.h"

#include <algorithm>
#include <atomic>

#include "app/app.h"
#include "common/guest_float.h"
#include "common/image.h"
#include "common/play.h"
#include "common/win32.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::CallGuest;
using kernel::R32;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_ViewAspect));

namespace {

constexpr float kWide = 16.0f / 9.0f;
constexpr float kNarrow = 4.0f / 3.0f;

std::atomic<float> g_game_aspect{0};  // the shape the game last gave its view, 0 before it has

constexpr double kWidth = 640;
constexpr double kCentre = kWidth / 2;
constexpr double kEdge = 1;  // a quad this close to a side reaches it

// nglListAddQuad's quad: four corners of x, y, u, v, colour
constexpr uint32_t kCorners = 4;
constexpr uint32_t kCornerBytes = 20;
constexpr uint32_t kTexture = 0x60;

// (font, characters, width out, height out, x scale, y scale)
constexpr uint32_t kMeasure = cod3::ByImage(0x82134B90, 0x8214CA50);
constexpr uint64_t kCheckMs = 250;  // the output's shape is looked up again after this

bool g_widget = false;
bool g_in_world = false;
bool g_level = false;

bool InPlay() { return g_level || cod3::Playing(); }

// in play the HUD keeps its distance from the side it is nearest, by thirds of the player's view
double Anchor(double centre) {
    double left = cod3::ViewLeft();
    double width = cod3::ViewWidth();
    if (centre < left + width / 3) return left;
    if (centre > left + width * 2 / 3) return left + width;
    return left + width / 2;
}

double Fit(double x, double anchor, double k) { return anchor + (x - anchor) * k; }

// the arguments survive the measuring
double TextWidth(PPCContext& ctx) {
    static const uint32_t size = mem::AllocSystem(8);
    PPCContext saved = ctx;
    ctx.f[1] = saved.f[4];
    ctx.f[2] = saved.f[5];
    CallGuest(ctx, kMeasure, {uint32_t(saved.r[3]), uint32_t(saved.r[4]), size, size + 4});
    ctx = saved;
    return double(R32(size));
}

}  // namespace

namespace cod3 {

float GameAspect() {
    float aspect = g_game_aspect;
    if (aspect) return aspect;
    return app::Widescreen() ? kWide : kNarrow;
}

float FrameAspect() {
    app::Mode m = app::CachedOutput();
    if (!m.height) return GameAspect();
    return std::max(float(m.width) / float(m.height), kNarrow);
}

double FitScale() {
    static double k = 1;
    static uint64_t checked = 0;
    uint64_t now = GetTickCount64();
    if (now - checked < kCheckMs) return k;
    checked = now;
    k = double(GameAspect()) / double(FrameAspect());
    return k;
}

void FitWidget(bool drawing) { g_widget = drawing; }

void FitInWorld(bool drawing) { g_in_world = drawing; }

void FitLevel(bool drawing) { g_level = drawing; }

// fades, bars and overlays across the screen stay across the frame; a picture across it outside play (a loading
// screen) keeps its shape, as everything there does
void FitQuad(uint32_t quad) {
    double k = FitScale();
    if (k == 1) return;
    float left = GF(quad);
    float right = left;
    for (uint32_t i = 1; i < kCorners; i++) {
        left = std::min(left, GF(quad + i * kCornerBytes));
        right = std::max(right, GF(quad + i * kCornerBytes));
    }
    if (left == right) return;
    double middle = (left + right) / 2;
    if (g_in_world) {
        for (uint32_t i = 0; i < kCorners; i++) {
            uint32_t at = quad + i * kCornerBytes;
            StoreFloat(at, float(Fit(GF(at), middle, k)));
        }
        return;
    }
    bool playing = InPlay();
    double view_left = playing ? ViewLeft() : 0;
    double view_right = playing ? view_left + ViewWidth() : kWidth;
    bool across = left <= view_left + kEdge && right >= view_right - kEdge;
    // a widget's own pictures (a turning compass rose) only ever poke past a side
    bool at_left = !across && !g_widget && left <= view_left + kEdge;
    bool at_right = !across && !g_widget && right >= view_right - kEdge;
    if (across && (playing || !R32(quad + kTexture))) return;
    bool keep_sides = !across;
    double anchor = playing && !at_left && !at_right ? Anchor(middle) : (view_left + view_right) / 2;
    for (uint32_t i = 0; i < kCorners; i++) {
        uint32_t at = quad + i * kCornerBytes;
        float x = GF(at);
        bool side = (at_left && x <= view_left + kEdge) || (at_right && x >= view_right - kEdge);
        if (keep_sides && side) continue;
        StoreFloat(at, float(Fit(x, anchor, k)));
    }
}

// f1 the line's left, f4 its x scale
void FitText(PPCContext& ctx) {
    double k = FitScale();
    if (k == 1) return;
    double anchor = InPlay() ? Anchor(ctx.f[1] + TextWidth(ctx) / 2) : kCentre;
    ctx.f[1] = Fit(ctx.f[1], anchor, k);
    ctx.f[4] *= k;
}

}  // namespace cod3

// (aspect): the view's width over its height; the game's own shape, which it set at boot, becomes the frame's. A half
// of a split screen is twice as wide
PPC_FUNC(GUEST(Game_ViewAspect)) {
    float aspect = float(ctx.f[1]);
    float halves = aspect == kWide * 2 || aspect == kNarrow * 2 ? 2.0f : 1.0f;
    float shape = aspect / halves;
    if (shape == kWide || shape == kNarrow) {
        g_game_aspect = shape;
        ctx.f[1] = cod3::FrameAspect() * halves;
    }
    GUEST_ORIG(Game_ViewAspect)(ctx, base);
}
