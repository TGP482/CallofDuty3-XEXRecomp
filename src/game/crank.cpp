// Guns turned by spinning the sticks, the left one sideways and the right one up and down. On the keyboard and mouse
// the mortar's barrel follows the mouse as the view does, and the move keys turn it slowly for fine aim.
#include <algorithm>

#include "common/guest_float.h"
#include "common/key_pad.h"
#include "common/keys.h"
#include "common/mouse.h"
#include "common/play.h"
#include "common/settings.h"
#include "common/think_steps.h"
#include "xdk/hle.h"

using kernel::CallGuest;
using kernel::R32;
using kernel::R8;
using kernel::W8;

PPC_EXTERN_FUNC(__imp__sub_8250C6D8);
PPC_EXTERN_FUNC(__imp__sub_8250F648);

namespace {

using namespace cod3;

enum Stick : uint32_t { kLeft, kRight };

// Client
constexpr uint32_t kPitch = 0x1664;
constexpr uint32_t kYaw = 0x1668;

constexpr uint32_t kFrameMs = 0x829C41E4;
constexpr float kMostTurn = 0.08f;  // a console frame's
constexpr float kKeyDegrees = 15.0f;  // a second

// the tutorial shows a hint for each stick until the player gets its event
constexpr uint32_t kHints = 0x829C91A0;  // a byte per stick, set while its event is due
constexpr uint32_t kEventNames[] = {0x8206A76C, 0x8206A77C};  // stick_rot_left, stick_rot_right
constexpr uint32_t kHashName = 0x820CEBB8;
constexpr uint32_t kNotify = 0x824927C0;  // (entity, event)
constexpr uint32_t kHintMs = 2000;  // of turning, long enough to read it

// degrees this frame, right and down positive
Motion BarrelTurn() {
    Motion mouse = Smoothed(TakeMotion());
    if (!Playing() || Paused()) return {};
    Motion push = MoveKeys();
    float scale = Get().mouse_sensitivity * kDegreesPerCount;
    float held = kKeyDegrees * float(R32(kFrameMs)) * 0.001f;
    float pitch_scale = Get().invert_mouse ? -scale : scale;
    return {mouse.x * scale + push.x * held, mouse.y * pitch_scale - push.y * held};
}

// one hint at a time, as the mouse turns both ways at once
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

}  // namespace

// (out cosine, out direction, stick): how far a stick spun since the last call. The game squares it, so more calls in a
// spin add up to less; it is called once a console frame and made up to what one of its frames would give
PPC_FUNC(sub_8250C6D8) {
    static ConsoleFrames frames[2];
    static uint32_t since[2];
    uint32_t cosine = uint32_t(ctx.r[3]);
    uint32_t stick = uint32_t(ctx.r[5]);
    since[stick] += R32(kFrameMs);
    if (!frames[stick].Pass(R32(kFrameMs))) return;
    __imp__sub_8250C6D8(ctx, base);
    float share = float(ConsoleFrames::kMs / std::max(since[stick], 1u));
    StoreFloat(cosine, 1.0f - (1.0f - GF(cosine)) * share);
    since[stick] = 0;
}

// before the game holds a frame's turn, f0, to the most it allows, however short the frame
void LimitCrankTurn(PPCContext& ctx, uint8_t*) {
    double most = kMostTurn * std::min(R32(kFrameMs) / 16.0, 1.0);
    ctx.f[0] = std::clamp(ctx.f[0], -most, most);
}

// (stick): turns the gun its way, called for the left stick, then the right
PPC_FUNC(sub_8250F648) {
    static Motion turn;
    uint32_t stick = uint32_t(ctx.r[3]);
    if (!AimingMortar() || !keys::KbmActive()) return __imp__sub_8250F648(ctx, base);
    if (stick == kLeft) turn = BarrelTurn();
    float degrees = stick == kLeft ? -turn.x : turn.y;
    if (degrees == 0) return;
    uint32_t angle = Client() + (stick == kLeft ? kYaw : kPitch);
    StoreFloat(angle, GF(angle) + degrees);
    NoteTurned(ctx, stick);
}
