// The HUD scale option's PC layout: places and sizes from Call of Duty 2's ui/hud.menu on PC.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <unordered_map>

#include "common/aspect.h"
#include "common/guest_float.h"
#include "common/hud_text.h"
#include "common/image.h"
#include "common/language.h"
#include "common/menu_mouse.h"
#include "common/options_menu.h"
#include "common/play.h"
#include "common/settings.h"
#include "common/sprint_meter.h"
#include "common/widescreen.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using cod3::Narrow;
using kernel::CallGuest;
using kernel::R32;
using kernel::R8;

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
using cod3::StoreFloat;

constexpr uint32_t kCheckpointReached = 0x8207714C;  // its name, INGAME_CHECKPOINT_REACHED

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
struct HudText {
    TextScale own;  // the game's
    TextScale set;  // the one last put on it
};
std::unordered_map<uint32_t, HudText> g_hud_texts;  // the texts the PC HUD shrinks

// PanelQuad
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

// Call of Duty 2's bomb watch, its middle at 58 335
constexpr double kWatchSize = 64;
constexpr double kWatchX = 58 - kWatchSize / 2;
constexpr double kWatchY = 335 - kWatchSize / 2;

// a line of text while it draws: where it goes, and where its first piece landed, so its shadow keeps its offset
struct TextLine {
    double to_x, to_y, height;
    bool placed = false;
    double x = 0, y = 0, ratio = 1;
};
TextLine* g_line = nullptr;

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

// how the game moves a widget into half of a split screen
enum class Split { High, Low, Unmoved };

// a half keeps the PC HUD's distances from its bottom
Place InView(Place place, Split split) {
    int view = cod3::SplitView();
    if (view != cod3::kTopHalf && view != cod3::kBottomHalf) return place;
    bool top = view == cod3::kTopHalf;
    if (split != Split::Unmoved) {
        place.y = 40 + (place.y - 40) * 5 / 12;
        if (!top) place.y += 200;
        else if (split == Split::Low) place.y += 20;
    }
    if (top) place.to_y -= 240;
    return place;
}

// a quarter of a split screen keeps the console's, which the game makes smaller
bool PcHud() { return cod3::Get().pc_hud && cod3::SplitView() < cod3::kQuarters; }

void DrawAt(const Place& pictures, const Place& text, PPCFunc* draw, PPCContext& ctx, uint8_t* base) {
    if (!PcHud()) return draw(ctx, base);
    PlaceScope scope(pictures, text);
    draw(ctx, base);
}

void DrawAt(const Place& place, PPCFunc* draw, PPCContext& ctx, uint8_t* base) {
    DrawAt(place, place, draw, ctx, base);
}

[[maybe_unused]] void DrawInWorld(PPCFunc* draw, PPCContext& ctx, uint8_t* base) {
    cod3::FitInWorld(true);
    draw(ctx, base);
    cod3::FitInWorld(false);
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
    CallGuest(ctx, SYM(Game_NarrowQuad), {quad, 1});
}

TextScale ReadScale(uint32_t text) { return {GF(text + kTextScaleX), GF(text + kTextScaleY)}; }

bool SameScale(TextScale a, TextScale b) { return a.x == b.x && a.y == b.y; }

TextScale WantedScale(TextScale own) {
    float scale = PcHud() ? kHintTextScale : 1.0f;
    return {own.x * scale, own.y * scale};
}

// true when the scales were changed, so the text needs laying out again
bool UpdateScale(uint32_t text, HudText& scales) {
    TextScale now = ReadScale(text);
    if (!SameScale(now, scales.set)) scales.own = now;  // the game set its own again
    scales.set = WantedScale(scales.own);
    if (SameScale(now, scales.set)) return false;
    StoreFloat(text + kTextScaleX, scales.set.x);
    StoreFloat(text + kTextScaleY, scales.set.y);
    return true;
}

void UpdateHintText(PPCContext& ctx, uint32_t widget) {
    uint32_t text = R32(widget + kHintText);
    if (!text) return;
    TextScale now = ReadScale(text);
    auto [it, added] = g_hud_texts.try_emplace(text, HudText{now, now});
    if (UpdateScale(text, it->second)) cod3::SetTextAgain(ctx, text);
}

void PlaceLine(PPCContext& ctx) {
    uint32_t height = R32(uint32_t(ctx.r[3]) + kFontHeight);
    if (!height || !ctx.f[5]) return;
    TextLine& line = *g_line;
    double scale = line.height / height;
    if (!line.placed) line = {line.to_x, line.to_y, line.height, true, ctx.f[1], ctx.f[2], scale / ctx.f[5]};
    ctx.f[1] = FromLeft(line.to_x) + (ctx.f[1] - line.x) * line.ratio;
    ctx.f[2] = line.to_y + (ctx.f[2] - line.y) * line.ratio;
    ctx.f[4] = cod3::NarrowText(scale, scale);
    ctx.f[5] = scale;
}

// multiplayer's is not narrowed towards the side
Place Compass(Split split) {
    return InView({cod3::kMultiplayer ? 79 : ConsoleLeft(102), 388, FromLeft(60), 420, 0.84}, split);
}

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
    if (g_line) PlaceLine(ctx);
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
        int row = int(R32(line + kMessageRow));
        TextLine placing{kMessageX, kMessageY - (kMessageLines - row) * kMessageHeight, kMessageHeight};
        g_line = &placing;
        CallGuest(ctx, R32(R32(line) + 4), {line});
    }
    g_line = nullptr;
}
#endif

#if HAS_Game_HudWatch
PPC_EXTERN_FUNC(GUEST_ORIG(Game_HudWatch));

// (HUD element, its place): a level's stopwatch, such as a bomb's, always 64 high
PPC_FUNC(GUEST(Game_HudWatch)) {
    if (cod3::Get().pc_hud) {
        uint32_t place = uint32_t(ctx.r[4]);
        StoreFloat(place, float(FromLeft(kWatchX)));
        StoreFloat(place + 4, float(kWatchY));
    }
    GUEST_ORIG(Game_HudWatch)(ctx, base);
}
#endif

// compass
PPC_FUNC(GUEST(Game_HudCompass)) { DrawAt(Compass(Split::High), GUEST_ORIG(Game_HudCompass), ctx, base); }

// jeep map, in the compass's place
PPC_FUNC(GUEST(Game_HudJeepMap)) { DrawAt(Compass(Split::Unmoved), GUEST_ORIG(Game_HudJeepMap), ctx, base); }

// tank positions, beside the compass
PPC_FUNC(GUEST(Game_HudTanks)) { DrawAt(Compass(Split::Low), GUEST_ORIG(Game_HudTanks), ctx, base); }

// stance
PPC_FUNC(GUEST(Game_HudStance)) {
    Place place = {ConsoleLeft(cod3::ByImage(170, 150)), 418, FromLeft(115), 444, 1.25};
    DrawAt(InView(place, Split::Low), cod3::DrawStance, ctx, base);
}

#if HAS_Game_HudRank
PPC_EXTERN_FUNC(GUEST_ORIG(Game_HudRank));

// rank, multiplayer's, over the stance
PPC_FUNC(GUEST(Game_HudRank)) {
    DrawAt(InView({ConsoleLeft(150), 359, FromLeft(121), 408}, Split::Low), GUEST_ORIG(Game_HudRank), ctx, base);
}
#endif

// ammo
PPC_FUNC(GUEST(Game_HudAmmo)) {
    DrawAt(InView({ConsoleRight(547), 429, FromRight(50), 455}, Split::Low), GUEST_ORIG(Game_HudAmmo), ctx, base);
}

// tank health, its right edge where the ammo's is
PPC_FUNC(GUEST(Game_HudTankHealth)) {
    DrawAt(InView({590, 426, FromRight(7), 455}, Split::Unmoved), GUEST_ORIG(Game_HudTankHealth), ctx, base);
}

// weapon name, left of the ammo
PPC_FUNC(GUEST(Game_HudWeaponName)) {
    DrawAt(InView({545, 375, FromRight(100), 455}, Split::High), GUEST_ORIG(Game_HudWeaponName), ctx, base);
}

// grenades, smoke above frag; multiplayer's own widget moves as one
PPC_FUNC(GUEST(Game_HudGrenades)) {
    if (cod3::kMultiplayer) {
        Place place = {ConsoleRight(558), 402, FromRight(60), 416, 0.83};
        return DrawAt(InView(place, Split::Low), GUEST_ORIG(Game_HudGrenades), ctx, base);
    }
    if (!cod3::Get().pc_hud) return GUEST_ORIG(Game_HudGrenades)(ctx, base);
    uint32_t widget = uint32_t(ctx.r[3]);
    if (!R8(widget + kWidgetShown) || R8(widget + kGrenadesHidden)) return;
    DrawGrenade(ctx, widget, {8, 12, 20}, 558, 416);
    DrawGrenade(ctx, widget, {16, 24}, 512, 376);
}

#if HAS_Game_HudWarStatus
PPC_EXTERN_FUNC(GUEST_ORIG(Game_HudWarStatus));

// War's flags, multiplayer's, in the middle of the view; the game places a half's as if it were a left quarter
PPC_FUNC(GUEST(Game_HudWarStatus)) {
    if (!cod3::SplitView()) return GUEST_ORIG(Game_HudWarStatus)(ctx, base);
    double left = cod3::ViewLeft();
    Place middle = {left ? 473.05 : 174.15, 0, left + cod3::ViewWidth() / 2, 0};
    PlaceScope scope(middle, middle);
    GUEST_ORIG(Game_HudWarStatus)(ctx, base);
}
#endif

#if HAS_Game_WorldObjectives
PPC_EXTERN_FUNC(GUEST_ORIG(Game_WorldObjectives));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_WorldItems));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_WorldHeads));

// icons over places in the world, multiplayer's: objectives, items such as ammo boxes, players' heads
PPC_FUNC(GUEST(Game_WorldObjectives)) { DrawInWorld(GUEST_ORIG(Game_WorldObjectives), ctx, base); }
PPC_FUNC(GUEST(Game_WorldItems)) { DrawInWorld(GUEST_ORIG(Game_WorldItems), ctx, base); }
PPC_FUNC(GUEST(Game_WorldHeads)) { DrawInWorld(GUEST_ORIG(Game_WorldHeads), ctx, base); }
#endif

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

// subtitles, where the game puts them in a split screen
PPC_FUNC(GUEST(Game_Subtitles)) {
    if (cod3::SplitView()) return GUEST_ORIG(Game_Subtitles)(ctx, base);
    DrawAt({320, 418, 320, 418, 0.75}, GUEST_ORIG(Game_Subtitles), ctx, base);
}

#if HAS_Game_TextInLanguage
PPC_EXTERN_FUNC(GUEST_ORIG(Game_TextInLanguage));

// (texts, name): a text in the player's language; a save reads as in Call of Duty 2 on PC, EXE_GAMESAVED
PPC_FUNC(GUEST(Game_TextInLanguage)) {
    bool saved = uint32_t(ctx.r[4]) == kCheckpointReached && cod3::Get().pc_hud;
    GUEST_ORIG(Game_TextInLanguage)(ctx, base);
    if (!saved) return;
    static const uint32_t text = [] {
        constexpr const char* kSaved[] = {"Game Saved", "Partie sauvegardée", "Partida guardada", "Partita salvata"};
        std::string words = cod3::Latin1(cod3::ForLanguage(kSaved));
        uint32_t at = mem::AllocSystem(uint32_t(words.size() + 1));
        std::memcpy(kernel::HostPtr(at), words.c_str(), words.size() + 1);
        return at;
    }();
    ctx.r[3] = text;
}
#endif
