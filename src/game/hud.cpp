// The HUD scale option's PC layout: places and sizes from Call of Duty 2's ui/hud.menu on PC.
#include <algorithm>
#include <cmath>
#include <cstring>

#include "common/aspect.h"
#include "common/menu_mouse.h"
#include "common/settings.h"
#include "common/widescreen.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using cod3::Narrow;
using kernel::CallGuest;
using kernel::R32;
using kernel::R8;

PPC_EXTERN_FUNC(__imp__sub_8212A8C8);
PPC_EXTERN_FUNC(__imp__sub_82134F70);
PPC_EXTERN_FUNC(__imp__sub_824C08A8);
PPC_EXTERN_FUNC(__imp__sub_824C14D0);
PPC_EXTERN_FUNC(__imp__sub_824C1430);
PPC_EXTERN_FUNC(__imp__sub_824C1BB8);
PPC_EXTERN_FUNC(__imp__sub_824C1C18);
PPC_EXTERN_FUNC(__imp__sub_824C1C98);
PPC_EXTERN_FUNC(__imp__sub_824C1D90);
PPC_EXTERN_FUNC(__imp__sub_824C1E38);
PPC_EXTERN_FUNC(__imp__sub_824C2088);
PPC_EXTERN_FUNC(__imp__sub_824C9D28);
PPC_EXTERN_FUNC(__imp__sub_824D0038);
PPC_EXTERN_FUNC(__imp__sub_8252CB98);

namespace {

constexpr uint32_t kCheckpointReached = 0x8207714C;  // its name, INGAME_CHECKPOINT_REACHED
constexpr uint32_t kLanguage = 0x829C91E8;  // cl_language, 0 is English
constexpr uint32_t kCvarValue = 32;

constexpr uint32_t kWidgetShown = 4;
constexpr uint32_t kGrenadesHidden = 36;

// use hint
constexpr uint32_t kHintIcons = 8;
constexpr uint32_t kHintIconCount = 133;
constexpr uint32_t kHintIcon = 544;  // the one shown

// PanelQuad
constexpr uint32_t kNarrowQuad = 0x824C7AE0;  // (quad, narrower or wider, around x)
constexpr uint32_t kQuadParts = 32;
constexpr uint32_t kQuadPartCount = 40;
constexpr uint32_t kPartCorners = 16;
constexpr uint32_t kCornerBytes = 20;

// where a point of the console HUD goes on the 640x480 screen, and the scale around it
struct Place {
    double x, y;
    double to_x, to_y;
    double scale = 1;
};

// set while a widget draws
const Place* g_pictures = nullptr;
const Place* g_text = nullptr;

// game messages: Call of Duty 2's window on PC, lines 12 high from 6, 100, the oldest on top
constexpr uint32_t kMessageLines = 4;
constexpr uint32_t kFirstMessage = 8;
constexpr uint32_t kMessageBytes = 380;
constexpr uint32_t kMessageText = 116;
constexpr uint32_t kMessageRow = 376;  // 3 is the newest
constexpr uint32_t kFontHeight = 28;
constexpr double kMessageX = 6;
constexpr double kMessageY = 100;
constexpr double kMessageHeight = 12;

// a message line while it draws: where its first piece landed, so its shadow keeps its offset
struct MessageLine {
    int row;
    bool placed = false;
    double x = 0, y = 0, ratio = 1;
};
MessageLine* g_message = nullptr;

struct PlaceScope {
    PlaceScope(const Place& pictures, const Place& text) {
        g_pictures = &pictures;
        g_text = &text;
    }
    ~PlaceScope() { g_pictures = g_text = nullptr; }
};

void Move(const Place& place, PPCContext& ctx) {
    ctx.f[1] = place.to_x + (ctx.f[1] - place.x) * place.scale;
    ctx.f[2] = place.to_y + (ctx.f[2] - place.y) * place.scale;
}

// the game narrows its left side about 50 and its right side about 590
double ConsoleLeft(double x) { return 50 + (x - 50) * Narrow(); }
double ConsoleRight(double x) { return 590 + (x - 590) * Narrow(); }

double FromLeft(double x) { return x * Narrow(); }
double FromRight(double x) { return 640 - x * Narrow(); }

void DrawAt(const Place& pictures, const Place& text, PPCFunc* draw, PPCContext& ctx, uint8_t* base) {
    if (!cod3::Get().pc_hud) return draw(ctx, base);
    PlaceScope scope(pictures, text);
    draw(ctx, base);
}

void DrawAt(const Place& place, PPCFunc* draw, PPCContext& ctx, uint8_t* base) {
    DrawAt(place, place, draw, ctx, base);
}

// icons are 1:1, 2:1 or 1:2 until narrowed
bool IsStretchedIcon(uint32_t quad) {
    if (!quad || !R32(quad + kQuadPartCount)) return false;
    uint32_t corners = R32(R32(quad + kQuadParts)) + kPartCorners;
    float x[4], y[4];
    for (uint32_t i = 0; i < 4; i++) {
        x[i] = GF(corners + i * kCornerBytes);
        y[i] = GF(corners + i * kCornerBytes + 4);
    }
    auto [left, right] = std::minmax_element(x, x + 4);
    auto [top, bottom] = std::minmax_element(y, y + 4);
    float shape = (*right - *left) / (*bottom - *top);
    return std::abs(shape - 1) < 0.01f || std::abs(shape - 2) < 0.01f || std::abs(shape - 0.5f) < 0.01f;
}

// the game narrows the HUD as it starts, before it adds the weapons' icons
void NarrowHintIcon(PPCContext& ctx, uint32_t widget) {
    uint32_t shown = R32(widget + kHintIcon);
    if (Narrow() == 1 || shown >= kHintIconCount) return;
    uint32_t quad = R32(widget + kHintIcons + shown * 4);
    if (!IsStretchedIcon(quad)) return;
    ctx.f[1] = 320;
    CallGuest(ctx, kNarrowQuad, {quad, 1});
}

void PlaceMessage(PPCContext& ctx) {
    uint32_t height = R32(uint32_t(ctx.r[3]) + kFontHeight);
    if (!height || !ctx.f[5]) return;
    double scale = kMessageHeight / height;
    MessageLine& line = *g_message;
    if (!line.placed) line = {line.row, true, ctx.f[1], ctx.f[2], scale / ctx.f[5]};
    ctx.f[1] = FromLeft(kMessageX) + (ctx.f[1] - line.x) * line.ratio;
    ctx.f[2] = kMessageY + line.row * kMessageHeight + (ctx.f[2] - line.y) * line.ratio;
    ctx.f[4] = cod3::NarrowText(scale, scale);
    ctx.f[5] = scale;
}

Place Compass() { return {ConsoleLeft(102), 388, FromLeft(60), 420, 0.84}; }

// a grenade's picture and count, (x) and (y) the picture's
void DrawGrenade(PPCContext& ctx, uint32_t widget, std::initializer_list<uint32_t> items, double x, double y) {
    Place picture = {ConsoleRight(x), 402, FromRight(60), y, 0.83};
    Place count = picture;
    count.scale = 1;
    PlaceScope scope(picture, count);
    for (uint32_t at : items) {
        uint32_t item = R32(widget + at);
        CallGuest(ctx, R32(R32(item) + 4), {item});
    }
}

}  // namespace

// (quad, corner, x, y)
PPC_FUNC(sub_8212A8C8) {
    if (g_pictures) Move(*g_pictures, ctx);
    __imp__sub_8212A8C8(ctx, base);
}

// nglListAddString (font, text, x, y, z, colour, x scale, y scale)
PPC_FUNC(sub_82134F70) {
    ctx.f[4] = cod3::NarrowText(ctx.f[4], ctx.f[5]);
    if (g_text) {
        Move(*g_text, ctx);
        ctx.f[4] *= g_text->scale;
        ctx.f[5] *= g_text->scale;
    }
    if (g_message) PlaceMessage(ctx);
    cod3::FitText(ctx);
    cod3::DrawnText text{uint32_t(ctx.r[3]), uint32_t(ctx.r[4]), ctx.f[1], ctx.f[2], ctx.f[4], ctx.f[5]};
    __imp__sub_82134F70(ctx, base);
    cod3::NoteMenuText(ctx, text);
}

// game messages, such as Objectives updated; the newest at the bottom, the console's rows packed up to the top
PPC_FUNC(sub_824C08A8) {
    if (!cod3::Get().pc_hud) return __imp__sub_824C08A8(ctx, base);
    uint32_t first = uint32_t(ctx.r[3]) + kFirstMessage;
    int empty = 0;
    for (uint32_t i = 0; i < kMessageLines; i++) empty += !R8(first + i * kMessageBytes + kMessageText);
    for (uint32_t i = 0; i < kMessageLines; i++) {
        uint32_t line = first + i * kMessageBytes;
        MessageLine placing{int(R32(line + kMessageRow)) - empty};
        g_message = &placing;
        CallGuest(ctx, R32(R32(line) + 4), {line});
    }
    g_message = nullptr;
}

// compass
PPC_FUNC(sub_824C9D28) { DrawAt(Compass(), __imp__sub_824C9D28, ctx, base); }

// jeep map, in the compass's place
PPC_FUNC(sub_824C14D0) { DrawAt(Compass(), __imp__sub_824C14D0, ctx, base); }

// tank positions, beside the compass
PPC_FUNC(sub_824C1BB8) { DrawAt(Compass(), __imp__sub_824C1BB8, ctx, base); }

// stance
PPC_FUNC(sub_824C2088) {
    DrawAt({ConsoleLeft(170), 418, FromLeft(115), 444, 1.25}, __imp__sub_824C2088, ctx, base);
}

// ammo
PPC_FUNC(sub_824C1E38) { DrawAt({ConsoleRight(547), 429, FromRight(50), 455}, __imp__sub_824C1E38, ctx, base); }

// tank health, its right edge where the ammo's is
PPC_FUNC(sub_824C1C18) { DrawAt({590, 426, FromRight(7), 455}, __imp__sub_824C1C18, ctx, base); }

// weapon name, left of the ammo
PPC_FUNC(sub_824C1C98) { DrawAt({545, 375, FromRight(100), 455}, __imp__sub_824C1C98, ctx, base); }

// grenades, smoke above frag
PPC_FUNC(sub_824C1D90) {
    if (!cod3::Get().pc_hud) return __imp__sub_824C1D90(ctx, base);
    uint32_t widget = uint32_t(ctx.r[3]);
    if (!R8(widget + kWidgetShown) || R8(widget + kGrenadesHidden)) return;
    DrawGrenade(ctx, widget, {8, 12, 20}, 558, 416);
    DrawGrenade(ctx, widget, {16, 24}, 512, 376);
}

// use hint
PPC_FUNC(sub_824C1430) {
    NarrowHintIcon(ctx, uint32_t(ctx.r[3]));
    DrawAt({320, 360, 320, 370}, {320, 310, 320, 324, 0.6}, __imp__sub_824C1430, ctx, base);
}

// subtitles
PPC_FUNC(sub_824D0038) { DrawAt({320, 418, 320, 418, 0.75}, __imp__sub_824D0038, ctx, base); }

// (texts, name): a text in the player's language; a save reads as in Call of Duty 2 on PC, EXE_GAMESAVED in its English
PPC_FUNC(sub_8252CB98) {
    bool saved = uint32_t(ctx.r[4]) == kCheckpointReached && cod3::Get().pc_hud;
    __imp__sub_8252CB98(ctx, base);
    if (!saved || R32(R32(kLanguage) + kCvarValue)) return;
    static const uint32_t text = [] {
        constexpr char kText[] = "Game Saved";
        uint32_t at = mem::AllocSystem(sizeof(kText));
        std::memcpy(kernel::HostPtr(at), kText, sizeof(kText));
        return at;
    }();
    ctx.r[3] = text;
}
