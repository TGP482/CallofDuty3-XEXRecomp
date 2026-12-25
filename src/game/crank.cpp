// Guns turned by spinning the sticks, the left one sideways and the right one up and down. On the keyboard and mouse
// a held move key spins the mortar's left one and circles of the mouse its right one, clockwise for right and up.
#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

#include "common/guest_float.h"
#include "common/key_pad.h"
#include "common/keys.h"
#include "common/mouse.h"
#include "common/play.h"
#include "common/think_steps.h"
#include "xdk/hle.h"

using kernel::CallGuest;
using kernel::R32;
using kernel::R8;
using kernel::W32;
using kernel::W8;

PPC_EXTERN_FUNC(__imp__sub_82508238);
PPC_EXTERN_FUNC(__imp__sub_8250C6D8);
PPC_EXTERN_FUNC(__imp__sub_8250F648);

namespace {

using namespace cod3;

enum Stick : uint32_t { kLeft, kRight };

constexpr uint32_t kFrameMs = 0x829C41E4;
constexpr float kMostTurn = 0.08f;  // a console frame's
constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kKeySpin = 3.0f * 2 * kPi / 1000;  // a ms, 3 turns a second
constexpr float kMouseGear = 2.0f;  // a hand circles about half as fast as a thumb
constexpr float kLeastCounts = 3.0f;  // a shorter move has no clear direction

// the tutorial shows a hint for each stick until the player gets its event
constexpr uint32_t kHints = 0x829C91A0;  // a byte per stick, set while its event is due
constexpr uint32_t kEventNames[] = {0x8206A76C, 0x8206A77C};  // stick_rot_left, stick_rot_right
constexpr uint32_t kHashName = 0x820CEBB8;
constexpr uint32_t kNotify = 0x824927C0;  // (entity, event)
constexpr uint32_t kHintMs = 2000;  // of turning, long enough to read it

// the game adds up a stick's spin each frame, then averages it over the time that took
constexpr uint32_t kGunTime = 0x829C41F4;  // ms so far, by stick
constexpr float kConsoleFrame = 16.67f;    // ms, six are just over a tenth of a second as on the console

// a battle action's stick
constexpr uint32_t kInputDef = 0x10;
constexpr uint32_t kLeftStick = 0x444;
constexpr uint32_t kInputTime = 0x5C;  // seconds so far

struct Spin {
    ConsoleFrames frames;
    int passed = 0;      // of the console's frames in this one
    uint32_t since = 0;  // ms since the stick was last read
    float turned = 0;    // by the keyboard and mouse when last read, clockwise positive
};
Spin g_spins[2];

// how far the way the mouse moves turned since the last call, so circles of any size count. A shake back and forth
// is no turn
float MouseSpin() {
    static std::optional<float> last;
    Motion m = TakeMotion();
    if (std::hypot(m.x, m.y) < kLeastCounts) {
        last.reset();
        return 0;
    }
    float heading = std::atan2(m.y, m.x);
    float turn = std::remainder(heading - last.value_or(heading), 2 * kPi);
    last = heading;
    return std::abs(turn) < kPi / 2 ? turn * kMouseGear : 0;
}

bool OnKeyboard() { return AtMortar() && keys::KbmActive(); }

// the game sends a stick's event only after a fast spin, and would take the next hint away unread
void NoteTurned(PPCContext& ctx, uint32_t stick) {
    static uint32_t turned_ms = 0;
    uint32_t due = R8(kHints + kLeft) ? kLeft : kRight;
    if (stick != due || !R8(kHints + stick)) return;
    turned_ms += R32(kFrameMs);
    if (turned_ms < kHintMs) return;
    turned_ms = 0;
    W8(kHints + stick, 0);
    uint32_t event = uint32_t(CallGuest(ctx, kHashName, {kEventNames[stick]}));
    CallGuest(ctx, kNotify, {Player(), event});
}

// runs what reads a stick and adds the frame to its time so far. Only the console's frames do either
void ReadSpin(PPCFunc* read, uint32_t stick, uint32_t time, float unit, PPCContext& ctx, uint8_t* base) {
    Spin& spin = g_spins[stick];
    spin.since += R32(kFrameMs);
    spin.passed = spin.frames.Pass(R32(kFrameMs));
    float before = GF(time);
    if (!spin.passed) StoreFloat(time, 0.0f);  // too early to average
    read(ctx, base);
    bool averaged = spin.passed && GF(time) == 0.0f;
    if (!averaged) StoreFloat(time, before + float(spin.passed) * kConsoleFrame * unit);
}

}  // namespace

// (out cosine, out direction, stick): how far a stick spun since the last call. The game squares it, so it is scaled to
// what the console's frames add up to
PPC_FUNC(sub_8250C6D8) {
    uint32_t cosine = uint32_t(ctx.r[3]);
    uint32_t direction = uint32_t(ctx.r[4]);
    uint32_t stick = uint32_t(ctx.r[5]);
    Spin& spin = g_spins[stick];
    if (!spin.passed) return;
    if (OnKeyboard()) {
        spin.turned = stick == kLeft ? MoveKeys().x * kKeySpin * float(spin.since) : MouseSpin();
        StoreFloat(cosine, std::cos(spin.turned));
        W32(direction, spin.turned > 0 ? uint32_t(-1) : 1);
    } else {
        __imp__sub_8250C6D8(ctx, base);
    }
    float even = float(spin.passed * ConsoleFrames::kMs / spin.since);
    StoreFloat(cosine, 1.0f - (1.0f - GF(cosine)) * even * even / float(spin.passed));
    spin.since = 0;
}

// (input, out strength) f1 seconds: a stick spun in a battle action. The strength goes by the frame's length, so short
// frames made it weaker
PPC_FUNC(sub_82508238) {
    if (ctx.f[1] <= 0.0) return __imp__sub_82508238(ctx, base);
    uint32_t input = uint32_t(ctx.r[3]);
    uint32_t stick = R32(R32(input + kInputDef) + kLeftStick) ? kLeft : kRight;
    float speed = float(GameSpeed());
    ctx.f[1] = ConsoleFrames::kMs * 0.001 * speed;
    ReadSpin(__imp__sub_82508238, stick, input + kInputTime, 0.001f * speed, ctx, base);
}

// before the game holds a frame's turn, f0, to the most it allows, however short the frame
void LimitCrankTurn(PPCContext& ctx, uint8_t*) {
    uint32_t ms = R32(kFrameMs);
    double most = ms < 16 ? kMostTurn * ms / ConsoleFrames::kMs : kMostTurn;
    ctx.f[0] = std::clamp(ctx.f[0], -most, most);
}

// (stick): turns the gun its way, called for the left stick, then the right
PPC_FUNC(sub_8250F648) {
    uint32_t stick = uint32_t(ctx.r[3]);
    uint32_t time = kGunTime + stick * 4;
    if (!OnKeyboard()) return ReadSpin(__imp__sub_8250F648, stick, time, 1.0f, ctx, base);
    uint8_t due = R8(kHints + stick);
    W8(kHints + stick, 0);
    ReadSpin(__imp__sub_8250F648, stick, time, 1.0f, ctx, base);
    W8(kHints + stick, due);
    if (g_spins[stick].turned != 0) NoteTurned(ctx, stick);
}
