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

#include "common/mouse.h"
#include "common/options_menu.h"
#include "common/play.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::CallGuest;
using kernel::R16;
using kernel::R32;
using kernel::R8;

PPC_EXTERN_FUNC(__imp__sub_820AD5E0);
PPC_EXTERN_FUNC(__imp__sub_824C4DB8);
PPC_EXTERN_FUNC(sub_824BFA70);

namespace {

using namespace cod3;

// FEMenuEntry, a row
constexpr uint32_t kRowMenu = 0x04;
constexpr uint32_t kRowDisabled = 0x24;  // vtable slot

// FEMenu
constexpr uint32_t kRows = 0x04;
constexpr uint32_t kSelected = 0x22;
constexpr uint32_t kRowCount = 0x26;
constexpr uint32_t kLocked = 0x30;  // a byte
constexpr uint32_t kControlValues = 0x50;   // the controls page's values, a menu beside its own
constexpr uint32_t kGameplayValues = 0x60;  // the gameplay page's
constexpr int kLayoutRows = 2;  // of the controls, stick and button layout, which open a page instead

// its vtable slots
constexpr uint32_t kPlaySound = 0x1C;
constexpr uint32_t kUp = 0x64;
constexpr uint32_t kDown = 0x68;
constexpr uint32_t kSelect = 0xA4;
constexpr uint32_t kStepUp = 0xCC;
constexpr uint32_t kListStepUp = 0x824C5E50;  // FEMenu's own, for a list of rows
constexpr uint32_t kNothing = 0x82144CA8;

// FEMenuSystem
constexpr uint32_t kMenus = 0x04;
constexpr uint32_t kCurrent = 0x0C;  // an index per player, below 0 for none

// DialogMenuSystem, its menu's answers are drawn by a box of their own
constexpr uint32_t kDialogs = 0x82A8DFF4;  // one per client, over the other menus
constexpr uint32_t kDialogBox = 0x34;
constexpr uint32_t kDialogPlayer = 0x3C;
constexpr uint32_t kAnswerCount = 0x38;  // in the menu
constexpr uint32_t kBoxPanel = 0x00;
constexpr uint32_t kBoxTitle = 0x04;
constexpr uint32_t kBoxMessage = 0x08;
constexpr uint32_t kBoxTexts = 0x18;
constexpr uint32_t kBoxTextCount = 4;
constexpr uint32_t kBoxSelected = 0x3C;  // a text, fewer answers start further down
constexpr uint32_t kSelectAnswer = 0x824BDDE8;  // (box, answer)
constexpr uint32_t kDrawText = 0x4C;  // a text's vtable slot, (selected)

// a menu system's vtable slots
constexpr uint32_t kPress = 0x44;  // (button, port)
constexpr uint32_t kRelease = 0x48;
constexpr uint32_t kPort = 0x58;
constexpr uint32_t kPlayer = 0x5C;  // (port)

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
        bool controls = box.menu == R32(menu + kControlValues);
        if (!controls && box.menu != R32(menu + kGameplayValues)) continue;
        if (!Contains(box, at, kValueMargin)) continue;
        int count = std::min(RowCount(menu), RowCount(box.menu));
        uint32_t button = at.x < (box.left + box.right) / 2 ? kButtonLeft : kButtonRight;
        for (int i = 0; i < count; i++) {
            if (RowAt(box.menu, i) != row) continue;
            bool opens = controls && i < kLayoutRows && !RecompPageShown();
            return Target{i, opens ? kButtonA : button};
        }
    }
    return std::nullopt;
}

std::optional<Target> FindAnswer(uint32_t menu, uint32_t box, ScreenPoint at) {
    int first = int(R32(box + kBoxSelected)) - Selected(menu);
    for (int i = 0; i < int(R32(menu + kAnswerCount)); i++) {
        uint32_t text = uint32_t(first + i);
        if (text >= kBoxTextCount) break;
        auto it = g_boxes.find(R32(box + kBoxTexts + text * 4));
        if (it != g_boxes.end() && Contains(it->second, at, kRowMargin)) return Target{i, kButtonA};
    }
    return std::nullopt;
}

void SelectDialogAnswer(PPCContext& ctx, uint32_t menu, uint32_t box, int answer) {
    CallGuest(ctx, Slot(menu, kSelect), {menu, uint32_t(answer), 1});
    CallGuest(ctx, kSelectAnswer, {box, uint32_t(answer)});
    CallGuest(ctx, Slot(menu, kPlaySound), {menu});
}

// from the row beside it, so the menu's own step does all that comes with a new selection
void SelectRow(PPCContext& ctx, uint32_t menu, int row, uint32_t port) {
    uint32_t entry = RowAt(menu, row);
    if (RowCount(menu) < 2 || uint8_t(CallGuest(ctx, Slot(entry, kRowDisabled), {entry}))) return;
    bool down = row > 0;
    CallGuest(ctx, Slot(menu, kSelect), {menu, uint32_t(down ? row - 1 : row + 1), 0});
    CallGuest(ctx, Slot(menu, down ? kDown : kUp), {menu, port});
}

bool DialogShown(uint32_t dialogs) {
    if (!dialogs) return false;
    return int32_t(R32(dialogs + kCurrent + R32(dialogs + kDialogPlayer) * 4)) >= 0;
}

void WorkMenu(PPCContext& ctx, uint32_t system) {
    static ScreenPoint last;
    std::optional<ScreenPoint> at = MenuPointer();
    uint32_t dialogs = R32(kDialogs + ClientIndex() * 4);
    uint32_t box = system == dialogs ? R32(system + kDialogBox) : 0;
    if (!at || (!box && DialogShown(dialogs))) return;
    uint32_t port = uint32_t(CallGuest(ctx, Slot(system, kPort), {system}));
    uint32_t player = uint32_t(CallGuest(ctx, Slot(system, kPlayer), {system, port}));
    int32_t current = int32_t(R32(system + kCurrent + player * 4));
    if (current < 0) return;
    uint32_t menu = R32(R32(system + kMenus) + uint32_t(current) * 4);
    if (!menu || R8(menu + kLocked) || !IsList(menu)) return;
    bool moved = at->x != last.x || at->y != last.y;
    last = *at;
    bool clicked = TakeClick();
    if (!moved && !clicked) return;
    std::optional<Target> target = box ? FindAnswer(menu, box, *at) : FindRow(menu, *at);
    if (!target && !box) target = FindValue(menu, *at);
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

bool cod3::MenuRowsShown() { return GetTickCount64() - g_drawn_ms < kFreshMs; }

void cod3::NoteMenuText(PPCContext& ctx, const DrawnText& text) {
    if (!g_drawing) return;
    constexpr uint32_t kMeasure = 0x82134B90;  // (font, characters, width out, height out, x scale, y scale)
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
PPC_FUNC(sub_820AD5E0) {
    uint32_t row = uint32_t(ctx.r[3]);
    uint32_t menu = R32(row + kRowMenu);
    if (menu && IsList(menu)) {
        g_drawing = row;
        g_boxes[row] = {.menu = menu};  // a text of several lines grows it again
    }
    __imp__sub_820AD5E0(ctx, base);
    g_drawing = 0;
}

// (dialog box): draws its panel, title, message and answers
PPC_FUNC(sub_824C4738) {
    uint32_t box = uint32_t(ctx.r[3]);
    auto draw_text = [&](uint32_t text, bool selected) {
        CallGuest(ctx, Slot(text, kDrawText), {text, selected});
    };
    ctx.r[3] = R32(box + kBoxPanel);
    sub_824BFA70(ctx, base);
    draw_text(R32(box + kBoxMessage), false);
    draw_text(R32(box + kBoxTitle), true);
    bool shown = DialogShown(R32(kDialogs + ClientIndex() * 4));
    for (uint32_t i = 0; i < kBoxTextCount; i++) {
        uint32_t text = R32(box + kBoxTexts + i * 4);
        if (!text) continue;
        g_drawing = shown ? text : 0;
        if (shown) g_boxes[text] = {.menu = box};
        draw_text(text, R32(box + kBoxSelected) == i);
    }
    g_drawing = 0;
}

// (menu system): its frame's presses
PPC_FUNC(sub_824C4DB8) {
    WorkMenu(ctx, uint32_t(ctx.r[3]));
    __imp__sub_824C4DB8(ctx, base);
}
