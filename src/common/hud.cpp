// The HUD scale option's PC layout: places and sizes from Call of Duty 2's ui/hud.menu on PC.
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <unordered_map>

#include "common/aspect.h"
#include "common/hud_text.h"
#include "common/image.h"
#include "common/menu_mouse.h"
#include "common/options_menu.h"
#include "common/settings.h"
#include "common/sprint_meter.h"
#include "common/widescreen.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using cod3::Narrow;
using kernel::CallGuest;
using kernel::R32;
using kernel::R8;
using kernel::W32;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_QuadCorner));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_AddString));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_HudJeepMap));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_HudHint));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_HudTanks));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_HudTankHealth));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_HudWeaponName));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_HudGrenades));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_HudAmmo));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_HudCompass));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_Subtitles));

namespace {

using cod3::ByImage;

constexpr uint32_t kCheckpointReached = 0x8207714C;  // its name, INGAME_CHECKPOINT_REACHED
constexpr uint32_t kLanguage = 0x829C91E8;  // cl_language, 0 is English
constexpr uint32_t kCvarValue = 32;

constexpr uint32_t kWidgetShown = 4;
constexpr uint32_t kGrenadesHidden = 36;

// use hint
constexpr uint32_t kHintIcons = ByImage(8, 12);
constexpr uint32_t kHintIconCount = ByImage(133, 138);
constexpr uint32_t kHintText = ByImage(540, 564);
constexpr uint32_t kHintIcon = ByImage(544, 568);  // the one shown
constexpr float kHintTextScale = 0.6f;  // Call of Duty 2's 0.21 over the console's 0.35

// FEText
constexpr uint32_t kTextScaleX = 56;
constexpr uint32_t kTextScaleY = 60;

struct TextScale {
    float x;
    float y;
};
std::unordered_map<uint32_t, TextScale> g_hud_texts;  // the game's own scales of the texts the PC HUD shrinks

// PanelQuad
constexpr uint32_t kNarrowQuad = ByImage(0x824C7AE0, 0x824E0EF0);  // (quad, narrower or wider, around x)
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

// game messages: Call of Duty 2's window on PC, lines 12 high at 6, the newest ending at 100
constexpr uint32_t kMessageLines = 4;
constexpr uint32_t kFirstMessage = 8;
constexpr uint32_t kMessageBytes = 380;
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
        cod3::FitWidget(true);
    }
    ~PlaceScope() {
        g_pictures = g_text = nullptr;
        cod3::FitWidget(false);
    }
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

TextScale ReadScale(uint32_t text) { return {GF(text + kTextScaleX), GF(text + kTextScaleY)}; }

bool SameScale(TextScale a, TextScale b) { return a.x == b.x && a.y == b.y; }

TextScale WantedScale(TextScale own) {
    float scale = cod3::Get().pc_hud ? kHintTextScale : 1.0f;
    return {own.x * scale, own.y * scale};
}

// true when the scales were changed, so the text needs laying out again
bool UpdateScale(uint32_t text, TextScale& own) {
    TextScale now = ReadScale(text);
    if (SameScale(now, WantedScale(own))) return false;
    if (!SameScale(now, own)) own = now;  // the game set its own again
    TextScale wanted = WantedScale(own);
    if (SameScale(now, wanted)) return false;
    W32(text + kTextScaleX, std::bit_cast<uint32_t>(wanted.x));
    W32(text + kTextScaleY, std::bit_cast<uint32_t>(wanted.y));
    return true;
}

void UpdateHintText(PPCContext& ctx, uint32_t widget) {
    uint32_t text = R32(widget + kHintText);
    if (!text) return;
    auto [it, added] = g_hud_texts.try_emplace(text, ReadScale(text));
    if (UpdateScale(text, it->second)) cod3::SetTextAgain(ctx, text);
}

void PlaceMessage(PPCContext& ctx) {
    uint32_t height = R32(uint32_t(ctx.r[3]) + kFontHeight);
    if (!height || !ctx.f[5]) return;
    double scale = kMessageHeight / height;
    MessageLine& line = *g_message;
    if (!line.placed) line = {line.row, true, ctx.f[1], ctx.f[2], scale / ctx.f[5]};
    ctx.f[1] = FromLeft(kMessageX) + (ctx.f[1] - line.x) * line.ratio;
    ctx.f[2] = kMessageY - (kMessageLines - line.row) * kMessageHeight + (ctx.f[2] - line.y) * line.ratio;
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
PPC_FUNC(GUEST(Game_QuadCorner)) {
    if (g_pictures) Move(*g_pictures, ctx);
    GUEST_ORIG(Game_QuadCorner)(ctx, base);
}

// nglListAddString (font, text, x, y, z, colour, x scale, y scale)
PPC_FUNC(GUEST(Game_AddString)) {
    ctx.r[4] = cod3::KeyboardTitleText(uint32_t(ctx.r[4]));
    ctx.f[4] = cod3::NarrowText(ctx.f[4], ctx.f[5]);
    if (g_text) {
        Move(*g_text, ctx);
        ctx.f[4] *= g_text->scale;
        ctx.f[5] *= g_text->scale;
    }
    if (g_message) PlaceMessage(ctx);
    cod3::FitText(ctx);
    cod3::AddAchievementRowIcon(ctx);
    cod3::DrawnText text{uint32_t(ctx.r[3]), uint32_t(ctx.r[4]), ctx.f[1], ctx.f[2], ctx.f[4], ctx.f[5]};
    GUEST_ORIG(Game_AddString)(ctx, base);
    cod3::NoteMenuText(ctx, text);
}

#if HAS_Game_HudMessages
PPC_EXTERN_FUNC(GUEST_ORIG(Game_HudMessages));

// game messages, such as Objectives updated, single player's
PPC_FUNC(GUEST(Game_HudMessages)) {
    if (!cod3::Get().pc_hud) return GUEST_ORIG(Game_HudMessages)(ctx, base);
    uint32_t first = uint32_t(ctx.r[3]) + kFirstMessage;
    for (uint32_t i = 0; i < kMessageLines; i++) {
        uint32_t line = first + i * kMessageBytes;
        MessageLine placing{int(R32(line + kMessageRow))};
        g_message = &placing;
        CallGuest(ctx, R32(R32(line) + 4), {line});
    }
    g_message = nullptr;
}
#endif

// compass
PPC_FUNC(GUEST(Game_HudCompass)) { DrawAt(Compass(), GUEST_ORIG(Game_HudCompass), ctx, base); }

// jeep map, in the compass's place
PPC_FUNC(GUEST(Game_HudJeepMap)) { DrawAt(Compass(), GUEST_ORIG(Game_HudJeepMap), ctx, base); }

// tank positions, beside the compass
PPC_FUNC(GUEST(Game_HudTanks)) { DrawAt(Compass(), GUEST_ORIG(Game_HudTanks), ctx, base); }

// stance
PPC_FUNC(GUEST(Game_HudStance)) {
    DrawAt({ConsoleLeft(170), 418, FromLeft(115), 444, 1.25}, cod3::DrawStance, ctx, base);
}

// ammo
PPC_FUNC(GUEST(Game_HudAmmo)) {
    DrawAt({ConsoleRight(547), 429, FromRight(50), 455}, GUEST_ORIG(Game_HudAmmo), ctx, base);
}

// tank health, its right edge where the ammo's is
PPC_FUNC(GUEST(Game_HudTankHealth)) {
    DrawAt({590, 426, FromRight(7), 455}, GUEST_ORIG(Game_HudTankHealth), ctx, base);
}

// weapon name, left of the ammo
PPC_FUNC(GUEST(Game_HudWeaponName)) {
    DrawAt({545, 375, FromRight(100), 455}, GUEST_ORIG(Game_HudWeaponName), ctx, base);
}

// grenades, smoke above frag; multiplayer's own widget moves as one
PPC_FUNC(GUEST(Game_HudGrenades)) {
    if (cod3::kMultiplayer) {
        return DrawAt({ConsoleRight(558), 402, FromRight(60), 416, 0.83}, GUEST_ORIG(Game_HudGrenades), ctx, base);
    }
    if (!cod3::Get().pc_hud) return GUEST_ORIG(Game_HudGrenades)(ctx, base);
    uint32_t widget = uint32_t(ctx.r[3]);
    if (!R8(widget + kWidgetShown) || R8(widget + kGrenadesHidden)) return;
    DrawGrenade(ctx, widget, {8, 12, 20}, 558, 416);
    DrawGrenade(ctx, widget, {16, 24}, 512, 376);
}

// use hint
PPC_FUNC(GUEST(Game_HudHint)) {
    uint32_t widget = uint32_t(ctx.r[3]);
    NarrowHintIcon(ctx, widget);
    UpdateHintText(ctx, widget);
    DrawAt({320, 360, 320, 370}, {320, 310, 320, 324}, GUEST_ORIG(Game_HudHint), ctx, base);
}

void cod3::ApplyHudTextScale(uint32_t text) {
    auto it = g_hud_texts.find(text);
    if (it != g_hud_texts.end()) UpdateScale(text, it->second);
}

// subtitles
PPC_FUNC(GUEST(Game_Subtitles)) { DrawAt({320, 418, 320, 418, 0.75}, GUEST_ORIG(Game_Subtitles), ctx, base); }

#if HAS_Game_TextInLanguage
PPC_EXTERN_FUNC(GUEST_ORIG(Game_TextInLanguage));

// (texts, name): a text in the player's language; a save reads as in Call of Duty 2 on PC, EXE_GAMESAVED in its English
PPC_FUNC(GUEST(Game_TextInLanguage)) {
    bool saved = uint32_t(ctx.r[4]) == kCheckpointReached && cod3::Get().pc_hud;
    GUEST_ORIG(Game_TextInLanguage)(ctx, base);
    if (!saved || R32(R32(kLanguage) + kCvarValue)) return;
    static const uint32_t text = [] {
        constexpr char kText[] = "Game Saved";
        uint32_t at = mem::AllocSystem(sizeof(kText));
        std::memcpy(kernel::HostPtr(at), kText, sizeof(kText));
        return at;
    }();
    ctx.r[3] = text;
}
#endif
