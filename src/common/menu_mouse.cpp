// The mouse in the game's menus. A moving cursor selects the row under it and a left click presses A on it, or left
// or right on either half of its value. A row is where its text was last drawn.
#include "common/menu_mouse.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <optional>
#include <unordered_map>

#include "common/image.h"
#include "common/mouse.h"
#include "common/options_menu.h"
#include "common/play.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::CallGuest;
using kernel::R16;
using kernel::R32;
using kernel::R8;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_DrawMenuRow));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_MenuFrame));

namespace {

using namespace cod3;

// FEMenuEntry, a row
constexpr uint32_t kRowMenu = 0x04;
constexpr uint32_t kRowDisabled = ByImage(0x24, 0x44);  // vtable slot

// FEMenu
constexpr uint32_t kRows = 0x04;
constexpr uint32_t kSelected = 0x22;
constexpr uint32_t kRowCount = 0x26;
constexpr uint32_t kLocked = 0x30;  // a byte
constexpr uint32_t kControlValues = 0x50;   // the controls page's values, a menu beside its own
constexpr uint32_t kGameplayValues = 0x60;  // the gameplay page's

constexpr uint32_t kSounds = 0x31;  // a byte, a new selection plays one

// its vtable slots
constexpr uint32_t kPlaySound = 0x1C;
constexpr uint32_t kUp = ByImage(0x64, 0x80);
constexpr uint32_t kDown = ByImage(0x68, 0x84);
constexpr uint32_t kSelect = ByImage(0xA4, 0xC0);
constexpr uint32_t kStepUp = ByImage(0xCC, 0xE8);
constexpr uint32_t kListStepUp = ByImage(0x824C5E50, 0x824DDFA8);  // FEMenu's own, for a list of rows
constexpr uint32_t kNothing = ByImage(0x82144CA8, 0x8215CA98);

// FEMenuSystem
constexpr uint32_t kMenus = 0x04;
constexpr uint32_t kCurrent = ByImage(0x0C, 0x1C);  // below 0 for none; single player's is an index per player

// DialogMenuSystem, its menu's answers are drawn by a box of their own
constexpr uint32_t kDialogs = ByImage(0x82A8DFF4, 0x82C6B2BC);  // one per client, over the other menus
constexpr uint32_t kDialogBox = ByImage(0x34, 0x2C);
constexpr uint32_t kDialogPlayer = 0x3C;
constexpr uint32_t kAnswerCount = ByImage(0x38, 0x4C);  // in the menu
constexpr uint32_t kDrawPanel = ByImage(0x824BFA70, 0x824D7AF8);  // (panel)
constexpr uint32_t kDrawText = 0x4C;  // a text's vtable slot, (selected)

// single player's box
constexpr uint32_t kBoxPanel = 0x00;
constexpr uint32_t kBoxTitle = 0x04;
constexpr uint32_t kBoxMessage = 0x08;
constexpr uint32_t kBoxTexts = 0x18;
constexpr uint32_t kBoxTextCount = 4;
constexpr uint32_t kBoxSelected = 0x3C;  // a text, fewer answers start further down
constexpr uint32_t kSelectAnswer = 0x824BDDE8;  // (box, answer)

// multiplayer's, a small box with two answers or a large one with two more texts
constexpr uint32_t kSmallPanel = 0x04;
constexpr uint32_t kLargePanel = 0x08;
constexpr uint32_t kSmallMessage = 0x0C;
constexpr uint32_t kSmallAnswers = 0x14;
constexpr uint32_t kLargeMessage = 0x1C;
constexpr uint32_t kLargeExtra = 0x20;  // drawn by its own slot 4
constexpr uint32_t kLargeAnswers = 0x24;
constexpr uint32_t kAnswers = 2;
constexpr uint32_t kAnswer = 0x38;  // the one picked, -1 for none
constexpr uint32_t kLarge = 0x3C;
constexpr uint32_t kClosing = 0x40;  // a byte, the box closes instead of drawing
constexpr uint32_t kBoxDialogs = 0x44;
constexpr uint32_t kCloseBox = 0x824E8390;  // (dialogs)
constexpr uint32_t kBehindLarge = 0x82BCCB24;  // a panel or null
constexpr uint32_t kShowAnswer = 0x824D50C8;  // (box, answer): lights it

// a menu system's vtable slots
constexpr uint32_t kPress = ByImage(0x44, 0x70);  // (button, port)
constexpr uint32_t kRelease = ByImage(0x48, 0x74);
constexpr uint32_t kPort = ByImage(0x58, 0x6C);
constexpr uint32_t kPlayer = 0x5C;  // (port), single player's

constexpr uint32_t kButtonLeft = 0x10;
constexpr uint32_t kButtonRight = 0x20;
constexpr uint32_t kButtonA = 0x40;

constexpr uint64_t kFreshMs = 250;  // a row not drawn for longer is gone
constexpr float kRowMargin = 6;
constexpr float kValueMargin = 24;  // takes in the arrows beside it

struct Box {
    uint32_t menu = 0;  // or a dialog's box
    float left = 0, top = 0, right = 0, bottom = 0;
    uint64_t ms = 0;
};
std::unordered_map<uint32_t, Box> g_boxes;  // by row, or a dialog's text
std::atomic<uint64_t> g_drawn_ms{0};
uint32_t g_drawing = 0;

struct Target {
    int row;
    uint32_t button;
};

uint32_t Slot(uint32_t object, uint32_t slot) { return R32(R32(object) + slot); }

uint32_t RowAt(uint32_t menu, int index) { return R32(R32(menu + kRows) + uint32_t(index) * 4); }

int RowCount(uint32_t menu) { return int16_t(R16(menu + kRowCount)); }

int Selected(uint32_t menu) { return int16_t(R16(menu + kSelected)); }

// up and down go through its rows
bool IsList(uint32_t menu) { return Slot(menu, kStepUp) == kListStepUp && Slot(menu, kUp) != kNothing; }

bool Contains(const Box& box, ScreenPoint at, float margin) {
    if (GetTickCount64() - box.ms > kFreshMs) return false;
    return at.x >= box.left - margin && at.x < box.right + margin && at.y >= box.top && at.y < box.bottom;
}

std::optional<Target> FindRow(uint32_t menu, ScreenPoint at) {
    for (int i = 0; i < RowCount(menu); i++) {
        auto it = g_boxes.find(RowAt(menu, i));
        if (it != g_boxes.end() && it->second.menu == menu && Contains(it->second, at, kRowMargin))
            return Target{i, kButtonA};
    }
    return std::nullopt;
}

// the row whose value is there
std::optional<Target> FindValue(uint32_t menu, ScreenPoint at) {
    for (const auto& [row, box] : g_boxes) {
        bool values = box.menu == R32(menu + kControlValues) || box.menu == RecompValues(menu);
        if (!values && box.menu != R32(menu + kGameplayValues)) continue;
        if (!Contains(box, at, kValueMargin)) continue;
        int count = std::min(RowCount(menu), RowCount(box.menu));
        uint32_t button = at.x < (box.left + box.right) / 2 ? kButtonLeft : kButtonRight;
        for (int i = 0; i < count; i++) {
            if (RowAt(box.menu, i) != row) continue;
            return Target{i, values && ValueOpens(menu, i) ? kButtonA : button};
        }
    }
    return std::nullopt;
}

uint32_t MultiplayerAnswers(uint32_t box) { return box + (R32(box + kLarge) ? kLargeAnswers : kSmallAnswers); }

// the answer's text, 0 for none
uint32_t AnswerText(uint32_t menu, uint32_t box, int answer) {
    if (kMultiplayer) return uint32_t(answer) < kAnswers ? R32(MultiplayerAnswers(box) + answer * 4) : 0;
    uint32_t text = uint32_t(int(R32(box + kBoxSelected)) - Selected(menu) + answer);
    return text < kBoxTextCount ? R32(box + kBoxTexts + text * 4) : 0;
}

std::optional<Target> FindAnswer(uint32_t menu, uint32_t box, ScreenPoint at) {
    for (int i = 0; i < int(R32(menu + kAnswerCount)); i++) {
        uint32_t text = AnswerText(menu, box, i);
        if (!text) break;
        auto it = g_boxes.find(text);
        if (it != g_boxes.end() && Contains(it->second, at, kRowMargin)) return Target{i, kButtonA};
    }
    return std::nullopt;
}

void SelectDialogAnswer(PPCContext& ctx, uint32_t menu, uint32_t box, int answer) {
    CallGuest(ctx, Slot(menu, kSelect), {menu, uint32_t(answer), 1});
    if (kMultiplayer) {
        kernel::W32(box + kAnswer, uint32_t(answer));
        CallGuest(ctx, kShowAnswer, {box, uint32_t(answer)});
    } else {
        CallGuest(ctx, kSelectAnswer, {box, uint32_t(answer)});
    }
    CallGuest(ctx, Slot(menu, kPlaySound), {menu});
}

// from the row beside it, so the menu's own step does all that comes with a new selection; multiplayer's step only
// selects, as here
void SelectRow(PPCContext& ctx, uint32_t menu, int row, uint32_t port) {
    uint32_t entry = RowAt(menu, row);
    if (RowCount(menu) < 2 || uint8_t(CallGuest(ctx, Slot(entry, kRowDisabled), {entry}))) return;
    if (kMultiplayer) {
        if (R8(menu + kSounds)) CallGuest(ctx, Slot(menu, kPlaySound), {menu});
        CallGuest(ctx, Slot(menu, kSelect), {menu, uint32_t(row), 1});
        return;
    }
    bool down = row > 0;
    CallGuest(ctx, Slot(menu, kSelect), {menu, uint32_t(down ? row - 1 : row + 1), 0});
    CallGuest(ctx, Slot(menu, down ? kDown : kUp), {menu, port});
}

// the index of the menu it shows, below 0 for none
int32_t CurrentMenu(PPCContext& ctx, uint32_t system, uint32_t port) {
    if (kMultiplayer) return int32_t(R32(system + kCurrent));
    uint32_t player = uint32_t(CallGuest(ctx, Slot(system, kPlayer), {system, port}));
    return int32_t(R32(system + kCurrent + player * 4));
}

bool DialogShown(uint32_t dialogs) {
    if (!dialogs) return false;
    if (kMultiplayer) return int32_t(R32(dialogs + kCurrent)) >= 0;
    return int32_t(R32(dialogs + kCurrent + R32(dialogs + kDialogPlayer) * 4)) >= 0;
}

void WorkMenu(PPCContext& ctx, uint32_t system) {
    static ScreenPoint last;
    std::optional<ScreenPoint> at = MenuPointer();
    uint32_t dialogs = R32(kDialogs + ClientIndex() * 4);
    uint32_t box = system == dialogs ? R32(system + kDialogBox) : 0;
    if (!at || (!box && DialogShown(dialogs))) return;
    uint32_t port = uint32_t(CallGuest(ctx, Slot(system, kPort), {system}));
    int32_t current = CurrentMenu(ctx, system, port);
    if (current < 0) return;
    uint32_t menu = R32(R32(system + kMenus) + uint32_t(current) * 4);
    if (!menu || R8(menu + kLocked) || !IsList(menu)) return;
    bool moved = at->x != last.x || at->y != last.y;
    last = *at;
    bool clicked = TakeClick();
    if (!moved && !clicked) return;
    std::optional<Target> target = box ? FindAnswer(menu, box, *at) : FindRow(menu, *at);
    // multiplayer's pages of values are not known
    if (!target && !box && !kMultiplayer) target = FindValue(menu, *at);
    if (!target) return;
    if (target->row != Selected(menu)) {
        if (box) SelectDialogAnswer(ctx, menu, box, target->row);
        else SelectRow(ctx, menu, target->row, port);
    }
    if (!clicked || target->row != Selected(menu)) return;
    CallGuest(ctx, Slot(system, kPress), {system, target->button, port});
    CallGuest(ctx, Slot(system, kRelease), {system, target->button, port});
}

}  // namespace

uint32_t cod3::DrawingRow(bool& first) {
    first = g_drawing && !g_boxes[g_drawing].ms;
    return g_drawing;
}

bool cod3::RowTextSpan(uint32_t row, float& left, float& right) {
    auto it = g_boxes.find(row);
    if (it == g_boxes.end() || !it->second.ms || GetTickCount64() - it->second.ms > kFreshMs) return false;
    left = it->second.left;
    right = it->second.right;
    return true;
}

bool cod3::MenuRowsShown() { return GetTickCount64() - g_drawn_ms < kFreshMs; }

void cod3::NoteMenuText(PPCContext& ctx, const DrawnText& text) {
    if (!g_drawing) return;
    // (font, characters, width out, height out, x scale, y scale)
    constexpr uint32_t kMeasure = ByImage(0x82134B90, 0x8214CA50);
    static const uint32_t size = mem::AllocSystem(8);
    ctx.f[1] = text.scale_x;
    ctx.f[2] = text.scale_y;
    CallGuest(ctx, kMeasure, {text.font, text.characters, size, size + 4});
    float left = float(text.x);
    float top = float(text.y);
    float right = left + float(R32(size));
    float bottom = top + float(R32(size + 4));
    uint64_t now = GetTickCount64();
    Box& box = g_boxes[g_drawing];
    if (!box.ms) {
        box = {box.menu, left, top, right, bottom, now};
    } else {
        box.left = std::min(box.left, left);
        box.top = std::min(box.top, top);
        box.right = std::max(box.right, right);
        box.bottom = std::max(box.bottom, bottom);
    }
    g_drawn_ms = now;
}

// (row): draws its text
PPC_FUNC(GUEST(Game_DrawMenuRow)) {
    uint32_t row = uint32_t(ctx.r[3]);
    uint32_t menu = R32(row + kRowMenu);
    if (menu && IsList(menu)) {
        g_drawing = row;
        g_boxes[row] = {.menu = menu};  // a text of several lines grows it again
    }
    GUEST_ORIG(Game_DrawMenuRow)(ctx, base);
    g_drawing = 0;
}

namespace {

void DrawText(PPCContext& ctx, uint32_t text, bool selected) {
    CallGuest(ctx, Slot(text, kDrawText), {text, selected});
}

// the answers are noted where they are drawn while the box is up
void DrawAnswers(PPCContext& ctx, uint32_t box, uint32_t texts, uint32_t count, uint32_t selected) {
    bool shown = DialogShown(R32(kDialogs + ClientIndex() * 4));
    for (uint32_t i = 0; i < count; i++) {
        uint32_t text = R32(texts + i * 4);
        if (!text) continue;
        g_drawing = shown ? text : 0;
        if (shown) g_boxes[text] = {.menu = box};
        DrawText(ctx, text, selected == i);
    }
    g_drawing = 0;
}

void DrawSinglePlayerBox(PPCContext& ctx, uint32_t box) {
    CallGuest(ctx, kDrawPanel, {R32(box + kBoxPanel)});
    DrawText(ctx, R32(box + kBoxMessage), false);
    DrawText(ctx, R32(box + kBoxTitle), true);
    DrawAnswers(ctx, box, box + kBoxTexts, kBoxTextCount, R32(box + kBoxSelected));
}

void DrawMultiplayerBox(PPCContext& ctx, uint32_t box) {
    if (R8(box + kClosing)) {
        CallGuest(ctx, kCloseBox, {R32(kDialogs + R32(box + kBoxDialogs) * 4)});
        kernel::W8(box + kClosing, 0);
        return;
    }
    if (!R32(box + kLarge)) {
        CallGuest(ctx, kDrawPanel, {R32(box + kSmallPanel)});
        DrawText(ctx, R32(box + kSmallMessage), false);
    } else {
        if (!R32(box + kLargePanel)) return;
        if (uint32_t behind = R32(kBehindLarge)) CallGuest(ctx, kDrawPanel, {behind});
        CallGuest(ctx, kDrawPanel, {R32(box + kLargePanel)});
        DrawText(ctx, R32(box + kLargeMessage), false);
        uint32_t extra = R32(box + kLargeExtra);
        CallGuest(ctx, Slot(extra, 4), {extra});
    }
    DrawAnswers(ctx, box, MultiplayerAnswers(box), kAnswers, R32(box + kAnswer));
}

}  // namespace

// (dialog box): draws its panel, texts and answers
PPC_FUNC(GUEST(Game_DrawDialogBox)) {
    if (kMultiplayer) DrawMultiplayerBox(ctx, uint32_t(ctx.r[3]));
    else DrawSinglePlayerBox(ctx, uint32_t(ctx.r[3]));
}

// (menu system): its frame's presses
PPC_FUNC(GUEST(Game_MenuFrame)) {
    WorkMenu(ctx, uint32_t(ctx.r[3]));
    GUEST_ORIG(Game_MenuFrame)(ctx, base);
}
