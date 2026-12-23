// The mouse in the game's menus. A moving cursor selects the row under it and a left click presses A on it, or left
// or right on either half of its value. A row is where its text was last drawn.
#include "common/menu_mouse.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <unordered_map>
#include <utility>

#include "common/aspect.h"
#include "common/image.h"
#include "common/menu_parts.h"
#include "common/mouse.h"
#include "common/options_menu.h"
#include "common/panel_rows.h"
#include "common/play.h"
#include "common/win32.h"

using kernel::CallGuest;
using kernel::R16;
using kernel::R32;
using kernel::R8;

#if HAS_Game_DrawMenuRow
PPC_EXTERN_FUNC(GUEST_ORIG(Game_DrawMenuRow));
#endif
PPC_EXTERN_FUNC(GUEST_ORIG(Game_MenuFrame));

namespace {

using namespace cod3;

// FEMenuEntry, a row
constexpr uint32_t kRowText = 0x10;  // multiplayer's, the value on a row with both
constexpr uint32_t kRowDisabled = ByImage(0x24, 0x44);  // vtable slot

// multiplayer's rows that hold a value, by vtable
constexpr uint32_t kChoiceRow = 0x820709EC;  // FEComboBox
constexpr uint32_t kChoiceLabel = 0x2C;
constexpr uint32_t kChoiceArrows[] = {0x30, 0x48};
constexpr uint32_t kPageRow = 0x82070B9C;  // FEDoubleEntry, opens a page and shows what is set there
constexpr uint32_t kPageLabel = 0x18;
constexpr uint32_t kSliderRow = 0x82070AC4;  // FESlider
constexpr uint32_t kSliderValue = 0x18;
constexpr uint32_t kSliderLeast = 0x1C;
constexpr uint32_t kSliderMost = 0x20;
constexpr uint32_t kSliderSounds = 0x28;  // a byte, each step plays one
constexpr uint32_t kSliderFill = 0x30;  // a picture as wide as its value
constexpr uint32_t kFillScale = 0x34;
constexpr uint32_t kQuadRight = 6;  // in the picture's quad, 16 bit with its left at 0

// UIListBox, inside the multiplayer menus whose rows are not their own
constexpr uint32_t kList = 0x820711E4;  // vtable
constexpr uint32_t kFirstListPlace = 0x4C;
constexpr uint32_t kLastListPlace = 0x94;
constexpr uint32_t kListLines = 0x04;
constexpr uint32_t kLineBytes = 0x10;
constexpr uint32_t kLineCellCount = 0x0C;
constexpr uint32_t kCellBytes = 0x18;
constexpr uint32_t kCellShown = 0x08;  // which of its items
constexpr uint32_t kCellItems = 0x0C;
constexpr uint32_t kListLastRow = 0x50;
constexpr uint32_t kListLineCount = 0x54;
constexpr uint32_t kListTop = 0x60;  // the row on its first line
constexpr uint32_t kListLine = 0x64;  // the selected one

// FEMenu
constexpr uint32_t kLocked = 0x30;  // a byte
constexpr uint32_t kControlValues = 0x50;   // the controls page's values, a menu beside its own
constexpr uint32_t kGameplayValues = 0x60;  // the gameplay page's

// its vtable slots
constexpr uint32_t kPlaySound = 0x1C;
constexpr uint32_t kUp = ByImage(0x64, 0x80);
constexpr uint32_t kDown = ByImage(0x68, 0x84);
constexpr uint32_t kSelect = ByImage(0xA4, 0xC0);
constexpr uint32_t kLeft = 0x88;  // multiplayer's
constexpr uint32_t kRight = 0x8C;
constexpr uint32_t kStepUp = ByImage(0xCC, 0xE8);
constexpr uint32_t kNothing = ByImage(0x82144CA8, 0x8215CA98);
constexpr uint32_t kOwnRowsUp = 0x820BC918;  // multiplayer's kUp in menus with no list

// FEMenuSystem
constexpr uint32_t kMenus = 0x04;
constexpr uint32_t kCurrent = ByImage(0x0C, 0x1C);  // below 0 for none; single player's is an index per player

// DialogMenuSystem, its menu's answers are drawn by a box of their own
constexpr uint32_t kDialogs = ByImage(0x82A8DFF4, 0x82C6B2BC);  // one per client, over the other menus
constexpr uint32_t kDialogBox = ByImage(0x34, 0x2C);
constexpr uint32_t kDialogPlayer = 0x3C;
constexpr uint32_t kAnswerCount = ByImage(0x38, 0x4C);  // in the menu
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
constexpr uint32_t kBehindLarge = 0x82BCCB24;  // a panel or null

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
constexpr float kBarMargin = 4;
constexpr float kScreenCentre = 320;

struct Box {
    uint32_t menu = 0;  // or a dialog's box
    float left = 0, top = 0, right = 0, bottom = 0;
    uint64_t ms = 0;
    uint64_t wanted_ms = 0;  // a menu on screen last had this text on a row
};
std::unordered_map<uint32_t, Box> g_boxes;  // by row, or by text for dialogs and multiplayer
std::atomic<uint64_t> g_drawn_ms{0};
uint32_t g_drawing = 0;

struct Target {
    int row;
    uint32_t button;
};

uint32_t Slot(uint32_t object, uint32_t slot) { return R32(R32(object) + slot); }

// up and down go through its rows
bool IsList(uint32_t menu) { return Slot(menu, kStepUp) == SYM(Game_ListStepUp) && Slot(menu, kUp) != kNothing; }

bool Contains(const Box& box, ScreenPoint at, float margin) {
    if (GetTickCount64() - box.ms > kFreshMs) return false;
    return at.x >= box.left - margin && at.x < box.right + margin && at.y >= box.top && at.y < box.bottom;
}

uint32_t ListIn(uint32_t menu) {
    if (!kMultiplayer || Slot(menu, kUp) == kOwnRowsUp) return 0;
    for (uint32_t place = kFirstListPlace; place <= kLastListPlace; place += 4)
        if (R32(menu + place) == kList) return menu + place;
    return 0;
}

int SelectedRow(uint32_t menu) {
    uint32_t list = ListIn(menu);
    return list ? int(R32(list + kListTop) + R32(list + kListLine)) : Selected(menu);
}

// a picture's first quad where aspect.cpp draws it
Bounds DrawnBounds(uint32_t picture) {
    Bounds b = QuadBounds(picture, 0);
    b.left = kScreenCentre + (b.left - kScreenCentre) * float(FitScale());
    b.right = kScreenCentre + (b.right - kScreenCentre) * float(FitScale());
    return b;
}

// calls see(row, text, its choice row when it is a value or 0) for each text on multiplayer's rows
template <class See>
void ForRowTexts(uint32_t menu, See see) {
    uint32_t list = ListIn(menu);
    if (!list) {
        for (int i = 0; i < RowCount(menu); i++) {
            uint32_t row = RowAt(menu, i);
            if (!row) continue;
            bool choice = R32(row) == kChoiceRow;
            uint32_t label = choice ? R32(row + kChoiceLabel) : R32(row) == kPageRow ? R32(row + kPageLabel) : 0;
            uint32_t text = R32(row + kRowText);
            if (label) see(i, label, 0u);
            if (text) see(i, text, choice ? row : 0u);
        }
        uint32_t values = RecompValues(menu);
        for (int i = 0; values && i < RowCount(values); i++) {
            uint32_t row = RowAt(values, i);
            see(i, R32(row + kRowText), row);
        }
        return;
    }
    int top = int(R32(list + kListTop));
    int shown = std::min(int(R32(list + kListLineCount)), int(R32(list + kListLastRow)) - top + 1);
    for (int i = 0; i < shown; i++) {
        uint32_t line = R32(list + kListLines) + uint32_t(i) * kLineBytes;
        for (uint32_t c = 0; c < R32(line + kLineCellCount); c++) {
            uint32_t cell = R32(line) + c * kCellBytes;
            uint32_t text = R32(R32(cell + kCellItems) + R32(cell + kCellShown) * 4);
            if (text) see(top + i, text, 0u);
        }
    }
}

// has these texts' places noted as they draw
void WantRowTexts(uint32_t menu) {
    ForRowTexts(menu, [](int, uint32_t text, uint32_t) { g_boxes[text].wanted_ms = GetTickCount64(); });
}

// a slider's bar at its most
Bounds SliderBar(uint32_t row) {
    uint32_t fill = R32(row + kSliderFill);
    if (!fill) return {};
    Bounds bar = DrawnBounds(fill);
    uint32_t quad = R32(R32(fill + kPictureQuads));
    float width = float(int16_t(R16(quad + kQuadRight)) - int16_t(R16(quad))) * GF(fill + kFillScale);
    bar.right = bar.left + width * float(FitScale());
    return bar;
}

// the row whose bar is there, -1 for none
int SliderAt(uint32_t menu, ScreenPoint at) {
    for (int i = 0; i < RowCount(menu); i++) {
        uint32_t row = RowAt(menu, i);
        if (!row || R32(row) != kSliderRow) continue;
        Bounds bar = SliderBar(row);
        bool across = bar.right > bar.left && at.x >= bar.left - kBarMargin && at.x <= bar.right + kBarMargin;
        if (across && at.y >= bar.top - kBarMargin && at.y <= bar.bottom + kBarMargin) return i;
    }
    return -1;
}

std::optional<Target> FindRowText(uint32_t menu, ScreenPoint at) {
    std::optional<Target> found;
    ForRowTexts(menu, [&](int row, uint32_t text, uint32_t choice) {
        Box box = g_boxes[text];
        bool recomps = choice && R32(choice) != kChoiceRow;
        for (uint32_t place : kChoiceArrows) {
            uint32_t arrow = choice && !recomps ? R32(choice + place) : 0;
            if (!arrow) continue;
            box.left = std::min(box.left, DrawnBounds(arrow).left);
            box.right = std::max(box.right, DrawnBounds(arrow).right);
        }
        if (!Contains(box, at, recomps ? kValueMargin : kRowMargin)) return;
        uint32_t side = at.x < (box.left + box.right) / 2 ? kButtonLeft : kButtonRight;
        found = Target{row, choice && !ValueOpens(menu, row) ? side : kButtonA};
    });
    int slider = found ? -1 : SliderAt(menu, at);
    if (slider >= 0) found = Target{slider, kButtonA};
    return found;
}

std::optional<Target> FindRow(uint32_t menu, ScreenPoint at) {
    if (kMultiplayer) return FindRowText(menu, at);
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
        CallGuest(ctx, SYM(Game_ShowAnswer), {box, uint32_t(answer)});
    } else {
        CallGuest(ctx, kSelectAnswer, {box, uint32_t(answer)});
    }
    CallGuest(ctx, Slot(menu, kPlaySound), {menu});
}

// a step at a time from the selected row, as multiplayer's menus change more than the selection with each
void StepToRow(PPCContext& ctx, uint32_t menu, int row, uint32_t port) {
    int away = row - SelectedRow(menu);
    uint32_t step = away > 0 ? kDown : kUp;
    for (int left = std::abs(away); left && SelectedRow(menu) != row; left--)
        CallGuest(ctx, Slot(menu, step), {menu, port});
}

// from the row beside it, so the menu's own step does all that comes with a new selection
void SelectRow(PPCContext& ctx, uint32_t menu, int row, uint32_t port) {
    if (ListIn(menu)) return StepToRow(ctx, menu, row, port);
    uint32_t entry = RowAt(menu, row);
    if (RowCount(menu) < 2 || uint8_t(CallGuest(ctx, Slot(entry, kRowDisabled), {entry}))) return;
    if (kMultiplayer) return StepToRow(ctx, menu, row, port);
    bool down = row > 0;
    CallGuest(ctx, Slot(menu, kSelect), {menu, uint32_t(down ? row - 1 : row + 1), 0});
    CallGuest(ctx, Slot(menu, down ? kDown : kUp), {menu, port});
}

// a slider pressed on its bar follows the mouse until the button is let go, in the menu's own steps so each page
// applies it
bool DragSlider(PPCContext& ctx, uint32_t menu, ScreenPoint at, uint32_t port) {
    static int dragged = -1;
    static bool held = false;
    bool before = std::exchange(held, GetAsyncKeyState(VK_LBUTTON) < 0);
    if (!held) dragged = -1;
    else if (!before) dragged = SliderAt(menu, at);
    if (dragged < 0 || dragged >= RowCount(menu)) return false;
    uint32_t row = RowAt(menu, dragged);
    if (!row || R32(row) != kSliderRow) return false;
    if (SelectedRow(menu) != dragged) SelectRow(ctx, menu, dragged, port);
    if (SelectedRow(menu) != dragged) return true;
    Bounds bar = SliderBar(row);
    float share = std::clamp((at.x - bar.left) / (bar.right - bar.left), 0.0f, 1.0f);
    int wanted = std::max(int(R32(row + kSliderLeast)), int(std::lround(share * float(R32(row + kSliderMost)))));
    int away = wanted - int(R32(row + kSliderValue));
    uint8_t sounds = R8(row + kSliderSounds);
    kernel::W8(row + kSliderSounds, 0);
    for (int left = std::abs(away); left; left--)
        CallGuest(ctx, Slot(menu, away < 0 ? kLeft : kRight), {menu, port});
    kernel::W8(row + kSliderSounds, sounds);
    return true;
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
    if (kMultiplayer && !box) WantRowTexts(menu);
    bool moved = at->x != last.x || at->y != last.y;
    last = *at;
    bool clicked = TakeClick();
    if (kMultiplayer && !box && DragSlider(ctx, menu, *at, port)) return;
    if (!moved && !clicked) return;
    std::optional<Target> target = box ? FindAnswer(menu, box, *at) : FindRow(menu, *at);
    if (!target && !box && !kMultiplayer) target = FindValue(menu, *at);
    if (!target) return;
    if (target->row != SelectedRow(menu)) {
        if (box) SelectDialogAnswer(ctx, menu, box, target->row);
        else SelectRow(ctx, menu, target->row, port);
    }
    if (!clicked || target->row != SelectedRow(menu)) return;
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

cod3::RowTextScope::RowTextScope(uint32_t text) : before(g_drawing) {
    auto it = kMultiplayer ? g_boxes.find(text) : g_boxes.end();
    if (it == g_boxes.end() || GetTickCount64() - it->second.wanted_ms > kFreshMs) return;
    it->second.ms = 0;
    g_drawing = text;
}

cod3::RowTextScope::~RowTextScope() { g_drawing = before; }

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
        box = {box.menu, left, top, right, bottom, now, box.wanted_ms};
    } else {
        box.left = std::min(box.left, left);
        box.top = std::min(box.top, top);
        box.right = std::max(box.right, right);
        box.bottom = std::max(box.bottom, bottom);
    }
    g_drawn_ms = now;
}

#if HAS_Game_DrawMenuRow
// (row): draws its text
PPC_FUNC(GUEST(Game_DrawMenuRow)) {
    constexpr uint32_t kRowMenu = 0x04;
    uint32_t row = uint32_t(ctx.r[3]);
    uint32_t menu = R32(row + kRowMenu);
    if (menu && IsList(menu)) {
        g_drawing = row;
        g_boxes[row] = {.menu = menu};  // a text of several lines grows it again
    }
    GUEST_ORIG(Game_DrawMenuRow)(ctx, base);
    g_drawing = 0;
}
#endif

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
    CallGuest(ctx, SYM(Game_DrawPanel), {R32(box + kBoxPanel)});
    DrawText(ctx, R32(box + kBoxMessage), false);
    DrawText(ctx, R32(box + kBoxTitle), true);
    DrawAnswers(ctx, box, box + kBoxTexts, kBoxTextCount, R32(box + kBoxSelected));
}

void DrawMultiplayerBox(PPCContext& ctx, uint32_t box) {
    if (R8(box + kClosing)) {
        CallGuest(ctx, SYM(Game_CloseBox), {R32(kDialogs + R32(box + kBoxDialogs) * 4)});
        kernel::W8(box + kClosing, 0);
        return;
    }
    if (!R32(box + kLarge)) {
        CallGuest(ctx, SYM(Game_DrawPanel), {R32(box + kSmallPanel)});
        DrawText(ctx, R32(box + kSmallMessage), false);
    } else {
        if (!R32(box + kLargePanel)) return;
        if (uint32_t behind = R32(kBehindLarge)) CallGuest(ctx, SYM(Game_DrawPanel), {behind});
        CallGuest(ctx, SYM(Game_DrawPanel), {R32(box + kLargePanel)});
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
