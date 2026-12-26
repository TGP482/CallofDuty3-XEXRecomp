#include "common/key_pad.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <mutex>
#include <numbers>

#include "app/app.h"
#include "common/image.h"
#include "common/keys.h"
#include "common/menu_mouse.h"
#include "common/mouse.h"
#include "common/play.h"
#include "common/settings.h"
#include "common/win32.h"
#include "core/input.h"
#include "core/log.h"

namespace cod3 {

namespace {

constexpr uint8_t kPadTrigger = 0x20;  // a trigger past this, or a stick past kPadStick, is the controller in use
constexpr int kPadStick = 16000;
constexpr float kFullStick = 32767.0f;
constexpr uint64_t kWheelTapMs = 50;  // a notch holds the d-pad this long, then lets go as long
constexpr float kStickCounts = 200.0f;  // mouse counts from the virtual stick's centre to its edge
constexpr float kSwingCounts = 40.0f;  // the same while swinging it, so a short shake counts
// rowing
constexpr float kRowFadeMs = 100.0f;  // how fast the way the mouse went is forgotten
constexpr float kRowCounts = 70.0f;  // less movement than this has no direction
constexpr float kWrongWayCounts = 100.0f;  // to the left partway, past this the oars slip
constexpr uint64_t kRowRestMs = 600;  // so do they without progress for this long

// keys that work the menus whatever they are bound to
struct MenuKey {
    uint8_t vk;
    uint16_t button;
};
constexpr MenuKey kMenuKeys[] = {
    {VK_UP, input::kDpadUp},     {VK_DOWN, input::kDpadDown}, {VK_LEFT, input::kDpadLeft},
    {VK_RIGHT, input::kDpadRight}, {VK_RETURN, input::kA},    {VK_SPACE, input::kStart},
    {VK_LBUTTON, input::kA},     {VK_ESCAPE, input::kB},      {VK_BACK, input::kB},
    {VK_RBUTTON, input::kB},     {VK_DELETE, input::kX},      {VK_TAB, input::kY},
};

struct ActionButton {
    keys::Action action;
    uint16_t button;
};
constexpr ActionButton kMoveButtons[] = {
    {keys::kForward, input::kDpadUp},
    {keys::kBackpedal, input::kDpadDown},
    {keys::kMoveLeft, input::kDpadLeft},
    {keys::kMoveRight, input::kDpadRight},
};
// the default controller layout, whose buttons battle actions show
constexpr ActionButton kBattleButtons[] = {
    {keys::kUse, input::kX},
    {keys::kReload, input::kX},
    {keys::kStandJump, input::kA},
    {keys::kJumpStanceUp, input::kA},
    {keys::kGoToCrouch, input::kB},
    {keys::kGoToProne, input::kB},
    {keys::kToggleCrouch, input::kB},
    {keys::kToggleProne, input::kB},
    {keys::kCrouch, input::kB},
    {keys::kProne, input::kB},
    {keys::kSwitchWeapon, input::kY},
    {keys::kFrag, input::kRightShoulder},
    {keys::kSmoke, input::kLeftShoulder},
    {keys::kMeleeBreath, input::kRightThumb},
    {keys::kMelee, input::kRightThumb},
    {keys::kBinoculars, input::kLeftThumb},
};
// the view and looking back
constexpr ActionButton kDrivingButtons[] = {
    {keys::kMeleeBreath, input::kRightThumb},
    {keys::kMelee, input::kRightThumb},
    {keys::kFrag, input::kRightShoulder},
    {keys::kSmoke, input::kLeftShoulder},
};

template <size_t N>
uint16_t HeldButtons(const ActionButton (&map)[N]) {
    uint16_t buttons = 0;
    for (const ActionButton& m : map)
        if (keys::Held(m.action)) buttons |= m.button;
    return buttons;
}

// keys already down, such as the use that started it, count only once pressed again
template <size_t N>
void SpendHeld(const ActionButton (&map)[N]) {
    for (const ActionButton& m : map)
        for (int slot = 0; slot < keys::kSlots; slot++) keys::Spend(keys::Key(m.action, slot));
}

// a new button press, a pulled trigger or a pushed stick; a drifting stick stays under the threshold
bool PadUsed(const input::Pad& pad) {
    static std::atomic<uint16_t> last{0};
    uint16_t pressed = pad.buttons & ~last.exchange(pad.buttons);
    bool triggers = pad.left_trigger > kPadTrigger || pad.right_trigger > kPadTrigger;
    auto pushed = [](int axis) { return std::abs(axis) > kPadStick; };
    return pressed || triggers || pushed(pad.lx) || pushed(pad.ly) || pushed(pad.rx) || pushed(pad.ry);
}

// each notch taps the d-pad
uint16_t WheelButtons() {
    static int queued = 0;
    static uint16_t button = 0;
    static uint64_t tap_ms = 0;
    queued += TakeWheel();
    uint64_t since = GetTickCount64() - tap_ms;
    if (queued && since >= kWheelTapMs * 2) {
        button = queued > 0 ? input::kDpadUp : input::kDpadDown;
        queued += queued > 0 ? -1 : 1;
        tap_ms = GetTickCount64();
        since = 0;
    }
    return since < kWheelTapMs ? button : 0;
}

uint16_t MenuButtons() {
    uint16_t buttons = HeldButtons(kMoveButtons) | WheelButtons();
    for (const MenuKey& k : kMenuKeys) {
        if (k.vk == VK_LBUTTON && MenuRowsShown()) continue;  // works the row under the cursor (menu_mouse.cpp)
        if (keys::Down(k.vk)) buttons |= k.button;
    }
    if ((buttons & input::kA) && AtTitle()) buttons |= input::kStart;
    return buttons;
}

uint16_t CinematicButtons() {
    bool skip = keys::Down(VK_ESCAPE) || keys::Down(VK_RETURN) || keys::Down(VK_SPACE);
    return skip ? input::kStart : 0;
}

void PushStick(int16_t& stick_x, int16_t& stick_y, Motion push) {
    if (!push.x && !push.y) return;
    float scale = kFullStick / std::max(std::hypot(push.x, push.y), 1.0f);
    stick_x = int16_t(push.x * scale);
    stick_y = int16_t(push.y * scale);
}

// rowing: the stick points where the mouse goes, up to start, then round the right to down. It never turns back by
// itself, but the wrong way or a long rest points it left, which slips
Motion RowStroke(Motion m, uint64_t since) {
    static Motion way{};
    static float turn = 0;  // degrees from up
    static float wrong = 0;
    static uint64_t rest = 0;
    static bool was_in_stroke = false;
    bool in_stroke = InStroke();
    if (in_stroke != was_in_stroke) {
        turn = wrong = 0;
        rest = 0;
    }
    was_in_stroke = in_stroke;
    float keep = std::exp(-float(since) / kRowFadeMs);
    way = {way.x * keep + m.x, way.y * keep - m.y};
    bool moving = std::hypot(way.x, way.y) >= kRowCounts;
    float angle = std::atan2(way.x, way.y) * 180 / std::numbers::pi_v<float>;
    if (!in_stroke) return {0, moving && std::abs(angle) < 60 ? 1.0f : 0.0f};
    if (turn >= 180) return {0, -1};
    rest += since;
    if (moving) {
        bool down = std::abs(angle) > 150 || (turn >= 120 && angle < 0);
        if (down) angle = 180;
        if (angle > turn + 1) {
            turn = angle;
            rest = 0;
        } else if (angle < -30) {
            wrong += std::max(-m.x, 0.0f);
        }
    }
    if (rest > kRowRestMs || wrong > kWrongWayCounts) return {-1, 0};
    float radians = turn * std::numbers::pi_v<float> / 180;
    return {std::sin(radians), std::cos(radians)};
}

// the move keys, else the mouse as a stick that stays where it was pushed, on both sticks; the controller keeps its
// own sticks while it was used last
void BattleSticks(input::Pad& pad, Motion push) {
    static float mouse_x = 0;
    static float mouse_y = 0;
    static uint64_t last_ms = 0;
    uint64_t now = GetTickCount64();
    uint64_t since = now - last_ms;
    if (since > 1000) mouse_x = mouse_y = 0;  // another action's
    last_ms = now;
    Motion m = TakeMotion();
    if (!keys::KbmActive()) {
        mouse_x = mouse_y = 0;
        return;
    }
    if (Rowing()) {
        if (!push.x && !push.y) push = RowStroke(m, since);
        PushStick(pad.lx, pad.ly, push);
        PushStick(pad.rx, pad.ry, push);
        return;
    }
    float counts = SwingingStick() ? kSwingCounts : kStickCounts;
    mouse_x += m.x / counts;
    mouse_y -= m.y / counts;
    float reach = std::max(std::hypot(mouse_x, mouse_y), 1.0f);
    mouse_x /= reach;
    mouse_y /= reach;
    if (!push.x && !push.y) push = {mouse_x, mouse_y};
    PushStick(pad.lx, pad.ly, push);
    PushStick(pad.rx, pad.ry, push);
}

void BattlePad(input::Pad& pad) {
    pad.buttons |= HeldButtons(kBattleButtons);
    bool attack_left = BothTriggers() || AttackOnLeft();  // in turn, each mouse button is the trigger on its side
    uint8_t& attack = attack_left ? pad.left_trigger : pad.right_trigger;
    uint8_t& aim = attack_left ? pad.right_trigger : pad.left_trigger;
    if (keys::Held(keys::kAttack)) attack = 255;
    if (keys::Held(keys::kToggleAim) || keys::Held(keys::kAim)) aim = 255;
    Motion push = MoveKeys();
    if (push.x || push.y) keys::NoteKbm(true);
    if (AtMortar()) return;  // the keys and the mouse spin its cranks (crank.cpp)
    if (ReturningGrenade()) PushStick(pad.lx, pad.ly, push);  // the mouse looks (mouse_look.cpp)
    else BattleSticks(pad, push);
}

void PlayPad(input::Pad& pad) {
    static bool was_battle = false;
    if (keys::Down(VK_ESCAPE)) pad.buttons |= input::kStart;
    if (keys::Held(keys::kScores)) pad.buttons |= input::kBack;
    bool battle = InBattleAction();
    if (battle && !was_battle) SpendHeld(kBattleButtons);
    was_battle = battle;
    if (battle) BattlePad(pad);
    else if (Driving()) pad.buttons |= HeldButtons(kDrivingButtons);
}

// diag: multiplayer's play, title and movie reads, till confirmed in game
void LogPlayState(bool playing) {
    if (!kMultiplayer) return;
    static std::atomic<int> last{-1};
    int now = int(playing) | int(AtTitle()) << 1 | int(InCinematic()) << 2 | int(MoviePlaying()) << 3;
    if (last.exchange(now) == now) return;
    LOGR("play: playing %d, title %d, cinematic %d, movie %d", now & 1, now >> 1 & 1, now >> 2 & 1, now >> 3 & 1);
}

}  // namespace

Motion MoveKeys() {
    return {float(keys::Held(keys::kMoveRight) - keys::Held(keys::kMoveLeft)),
            float(keys::Held(keys::kForward) - keys::Held(keys::kBackpedal))};
}

void UpdateKeyMode(bool playing) {
    static std::atomic<bool> was_playing{false};
    if (was_playing.exchange(playing) == playing) return;
    TakeWheel();
    if (!playing) keys::SpendAll();
    for (const MenuKey& k : kMenuKeys) keys::Spend(k.vk);  // a held move key walks on into play
}

void MergeKeys(input::Pad& pad) {
    static std::once_flag first;  // the first prompts come before any input
    std::call_once(first, [] { keys::NoteKbm(!input::PadConnected(app::Get().players[0].pad)); });
    if (PadUsed(pad)) keys::NoteKbm(false);
    pad.connected = true;
    if (!keys::Listening()) return;
    uint16_t before = pad.buttons;
    bool playing = Playing();
    LogPlayState(playing);
    UpdateKeyMode(playing);
    if (playing) PlayPad(pad);
    else if (InCinematic()) pad.buttons |= CinematicButtons();
    else pad.buttons |= MenuButtons();
    if (pad.buttons != before) keys::NoteKbm(true);
}

void Rumble(int port, uint16_t& left, uint16_t& right) {
    bool silent = port == input::KeyboardPort() && keys::KbmActive();
    uint32_t strength = silent ? 0 : Get().vibration_strength;
    left = uint16_t(std::min<uint32_t>(left * strength / 100, 0xFFFF));
    right = uint16_t(std::min<uint32_t>(right * strength / 100, 0xFFFF));
}

}  // namespace cod3
