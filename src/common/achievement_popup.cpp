#include "common/achievement_popup.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <deque>
#include <iterator>
#include <string>

#include "app/app.h"
#include "common/achievement_icons.h"
#include "common/aspect.h"
#include "common/game_text.h"
#include "common/guest_float.h"
#include "common/image.h"
#include "common/language.h"
#include "common/translations.h"
#include "common/widescreen.h"
#include "kernel/memory.h"
#include "xam/xam.h"
#include "xdk/hle.h"

using kernel::CallGuest;
using kernel::W32;

namespace {

using Clock = std::chrono::steady_clock;

constexpr double kShowSeconds = 7.0;
constexpr double kFadeSeconds = 0.5;
constexpr double kMaxFrameSeconds = 0.1;  // a load's long frame counts no more than this

// the 640x480 screen, at Overlord Fix's sizes
constexpr double kScreenWidth = 640;
constexpr double kTop = 18;
constexpr double kPadding = 7.5;
constexpr double kLineGap = 4.5;
constexpr double kTitleSize = 12;
constexpr double kNameSize = 15;
constexpr double kDescriptionSize = 10.5;
constexpr uint32_t kTitleColour = 0xE6F5A80A;
constexpr uint32_t kNameColour = 0xFFFFFFFF;
constexpr uint32_t kDescriptionColour = 0xFFE6E6E6;
constexpr uint32_t kPanelColour = 0xC0000000;
constexpr uint32_t kIconColour = 0xFFFFFFFF;

// text sorts in front of the icon, the icon in front of the panel
constexpr double kTextZ = -9999;
constexpr double kIconZ = -9998;
constexpr double kPanelZ = -9997;

// nglQuad: four corners of x, y, u, v, colour, then z and at +0x60 the texture
// (quad): untextured, white, corners' uv the whole texture
constexpr uint32_t kInitQuad = cod3::ByImage(0x8212A7B0, 0x821424E0);
constexpr uint32_t kAddQuad = cod3::ByImage(0x8212AC58, 0x82142988);  // (quad): copied into the frame
constexpr uint32_t kCornerColour = 16;
constexpr uint32_t kQuadZ = 0x50;
constexpr uint32_t kQuadTexture = 0x60;
constexpr uint32_t kQuadBytes = 0x68;

constexpr uint32_t kLineChars = 128;

struct Line {
    double size;
    uint32_t colour;
    uint32_t text = 0;
    double width = 0;
};

using Box = cod3::ScreenBox;

std::deque<uint16_t> g_queue;
xam::Achievement g_shown;
double g_age = kShowSeconds;

double FrameSeconds() {
    static Clock::time_point last = Clock::now();
    Clock::time_point now = Clock::now();
    double seconds = std::chrono::duration<double>(now - last).count();
    last = now;
    return std::min(seconds, kMaxFrameSeconds);
}

xam::Achievement Find(uint16_t id) {
    for (const xam::Achievement& a : cod3::GameAchievements()) {
        if (a.id == id) return a;
    }
    return {};
}

// false when none is shown; the next one starts once the last is done
bool UpdateShown() {
    for (uint16_t id : xam::TakeUnlocked()) g_queue.push_back(id);
    g_age += FrameSeconds();
    if (g_age < kShowSeconds) return true;
    if (g_queue.empty()) return false;
    g_shown = Find(g_queue.front());
    g_queue.pop_front();
    g_age = 0;
    return true;
}

uint32_t PutText(uint32_t at, const std::string& text) {
    uint32_t n = 0;
    for (; n < text.size() && n + 1 < kLineChars; n++) kernel::W8(at + n, uint8_t(text[n]));
    kernel::W8(at + n, 0);
    return at;
}

uint32_t Faded(uint32_t colour, double alpha) {
    uint32_t a = uint32_t((colour >> 24) * alpha + 0.5);
    return a << 24 | (colour & 0xFFFFFF);
}

void AddQuad(PPCContext& ctx, const Box& box, uint32_t colour, double z, uint32_t texture) {
    static const uint32_t quad = mem::AllocSystem(kQuadBytes);
    if (!quad) return;
    CallGuest(ctx, kInitQuad, {quad});
    double xs[] = {box.x, box.x + box.width, box.x, box.x + box.width};
    double ys[] = {box.y, box.y, box.y + box.height, box.y + box.height};
    for (uint32_t i = 0; i < 4; i++) {
        uint32_t corner = quad + i * cod3::kCornerBytes;
        cod3::StoreFloat(corner, float(xs[i]));
        cod3::StoreFloat(corner + 4, float(ys[i]));
        W32(corner + kCornerColour, colour);
    }
    cod3::StoreFloat(quad + kQuadZ, float(z));
    W32(quad + kQuadTexture, texture);
    CallGuest(ctx, kAddQuad, {quad});
}

void DrawShown(PPCContext& ctx, double alpha) {
    static const uint32_t texts = mem::AllocSystem(kLineChars * 3);
    if (!texts) return;
    Line lines[] = {{kTitleSize, kTitleColour}, {kNameSize, kNameColour}, {kDescriptionSize, kDescriptionColour}};
    lines[0].text = PutText(texts, cod3::GameWords("ACHIEVEMENT UNLOCKED"));
    lines[1].text = PutText(texts + kLineChars, g_shown.name);
    lines[2].text = PutText(texts + kLineChars * 2, g_shown.description);
    double text_w = 0;
    double text_h = -kLineGap;
    for (Line& line : lines) {
        line.width = cod3::GameTextWidth(ctx, line.text, line.size);
        text_w = std::max(text_w, line.width);
        text_h += line.size + kLineGap;
    }
    if (text_w <= 0) return;

    // the screen is stretched sideways on a wide screen, so widths are narrowed to keep the shapes
    double narrow = cod3::Narrow();
    double pad_x = kPadding * narrow;
    uint32_t icon = g_shown.image ? cod3::AchievementTexture(g_shown.image) : 0;
    double icon_w = icon ? text_h * narrow : 0;
    double text_x = icon ? pad_x * 2 + icon_w : pad_x;
    Box panel{0, kTop, text_x + text_w + pad_x, text_h + kPadding * 2};
    panel.x = (kScreenWidth - panel.width) / 2;
    AddQuad(ctx, panel, Faded(kPanelColour, alpha), kPanelZ, 0);
    if (icon) {
        Box picture{panel.x + pad_x, kTop + kPadding, icon_w, text_h};
        AddQuad(ctx, picture, Faded(kIconColour, alpha), kIconZ, icon);
    }
    double y = kTop + kPadding;
    for (const Line& line : lines) {
        cod3::AddGameText(ctx, line.text, panel.x + text_x, y, line.size, Faded(line.colour, alpha), kTextZ);
        y += line.size + kLineGap;
    }
}

}  // namespace

std::vector<xam::Achievement> cod3::PanelAchievements() {
    std::vector<xam::Achievement> list = xam::Achievements(app::BootLanguage());
    for (xam::Achievement& a : list) {
        for (std::string* text : {&a.name, &a.description, &a.locked_description}) {
            text->erase(text->find_last_not_of("\r\n ") + 1);
            // no curly apostrophe in Latin-1 or the panel's font
            for (size_t at; (at = text->find("’")) != std::string::npos;) text->replace(at, std::strlen("’"), "'");
        }
    }
    return list;
}

std::vector<xam::Achievement> cod3::GameAchievements() {
    std::vector<xam::Achievement> list = PanelAchievements();
    for (xam::Achievement& a : list) {
        for (std::string* text : {&a.name, &a.description, &a.locked_description}) *text = Latin1(*text);
    }
    return list;
}

void cod3::ArrangeAchievements(std::vector<xam::Achievement>& list) {
    static constexpr uint16_t kRanked[] = {53, 54, 55, 56, 60, 63, 66, 68, 72};
    std::erase_if(list, [](const xam::Achievement& a) {
        return std::find(std::begin(kRanked), std::end(kRanked), a.id) != std::end(kRanked);
    });
    std::stable_partition(list.begin(), list.end(), [](const xam::Achievement& a) { return a.unlocked != 0; });
}

void cod3::AddAchievementPicture(PPCContext& ctx, uint32_t image, const ScreenBox& box, uint32_t colour, double z) {
    uint32_t texture = image ? AchievementTexture(image) : 0;
    if (texture) AddQuad(ctx, box, colour, z, texture);
}

void cod3::DrawAchievementPopup(PPCContext& ctx) {
    // off, unlocks are dropped rather than shown once it is on again
    if (!app::Get().achievement_notification) {
        xam::TakeUnlocked();
        g_queue.clear();
        g_age = kShowSeconds;
        return;
    }
    if (!UpdateShown()) return;
    DrawShown(ctx, std::clamp(std::min(g_age, kShowSeconds - g_age) / kFadeSeconds, 0.0, 1.0));
}
