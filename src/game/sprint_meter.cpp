// SPRINT's meter, as in multiplayer: the stance figure is drawn faint, the sprint left filled in solid from its feet.
#include <algorithm>
#include <bit>

#include "common/play.h"
#include "common/settings.h"
#include "common/sprint_meter.h"
#include "xdk/hle.h"

using kernel::CallGuest;
using kernel::R32;
using kernel::R8;
using kernel::W32;
using kernel::W8;

PPC_EXTERN_FUNC(__imp__sub_824C2088);

namespace {

// IGOStanceWidget
constexpr uint32_t kShown = 0x04;
constexpr uint32_t kFigures = 0x0C;  // the second of a picture pair per stance
constexpr uint32_t kPairBytes = 8;
constexpr uint32_t kStance = 0x24;  // standing, crouched, prone
constexpr uint32_t kFlashing = 0x30;  // the figure shows a moment after a stance change

// PanelQuad vtable
constexpr uint32_t kDraw = 0x04;
constexpr uint32_t kSetAlpha = 0x88;

// nglListAddQuad's quad: four corners of x, y, u, v, colour
constexpr uint32_t kCorners = 4;
constexpr uint32_t kCornerBytes = 20;
constexpr uint32_t kY = 4;
constexpr uint32_t kV = 12;

// gentity, gclient
constexpr uint32_t kClient = 0x210;
constexpr uint32_t kFlags = 0xD0;
constexpr uint32_t kMounted = 0x100000;  // on a turret or in a vehicle
constexpr uint32_t kSprintLeft = 0x470;  // 1 is full, run down and recharged by the movement code

constexpr float kFaint = 0.5f;

float g_fill = 1;  // the share of a quad drawn, from its bottom

void StoreFloat(uint32_t at, float v) { W32(at, std::bit_cast<uint32_t>(v)); }

void DrawFigure(PPCContext& ctx, uint32_t figure, float alpha, float fill) {
    uint32_t vtable = R32(figure);
    ctx.f[1] = alpha;
    CallGuest(ctx, R32(vtable + kSetAlpha), {figure});
    g_fill = fill;
    CallGuest(ctx, R32(vtable + kDraw), {figure});
    g_fill = 1;
}

}  // namespace

// (widget)
void cod3::DrawStance(PPCContext& ctx, uint8_t* base) {
    uint32_t widget = uint32_t(ctx.r[3]);
    uint32_t player = Player();
    uint32_t client = player ? R32(player + kClient) : 0;
    bool meter = Get().sprint && client && R8(widget + kShown) && !(R32(client + kFlags) & kMounted);
    if (!meter) return __imp__sub_824C2088(ctx, base);
    // the meter shows the figure, so the game's own flash of it is left out
    uint8_t flashing = R8(widget + kFlashing);
    W8(widget + kFlashing, 0);
    __imp__sub_824C2088(ctx, base);
    W8(widget + kFlashing, flashing);
    uint32_t figure = R32(widget + kFigures + R32(widget + kStance) * kPairBytes);
    if (!figure) return;
    float left = std::clamp(GF(client + kSprintLeft), 0.0f, 1.0f);
    if (left > 0) DrawFigure(ctx, figure, 1.0f, left);
    DrawFigure(ctx, figure, kFaint, 1.0f);
}

void cod3::ClipQuad(uint32_t quad) {
    if (g_fill >= 1) return;
    float top = GF(quad + kY);
    float bottom = top;
    float bottom_v = GF(quad + kV);
    for (uint32_t i = 1; i < kCorners; i++) {
        float y = GF(quad + i * kCornerBytes + kY);
        top = std::min(top, y);
        if (y > bottom) {
            bottom = y;
            bottom_v = GF(quad + i * kCornerBytes + kV);
        }
    }
    for (uint32_t i = 0; i < kCorners; i++) {
        uint32_t corner = quad + i * kCornerBytes;
        float y = GF(corner + kY);
        if (y >= bottom) continue;
        StoreFloat(corner + kY, bottom - (bottom - y) * g_fill);
        StoreFloat(corner + kV, bottom_v + (GF(corner + kV) - bottom_v) * g_fill);
    }
}
