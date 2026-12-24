// Guns turned by spinning the sticks, the left one sideways and the right one up and down. On the keyboard and mouse
// the mortar's barrel follows the mouse as the view does, and the move keys turn it slowly for fine aim.
#include <algorithm>

#include "common/guest_float.h"
#include "common/key_pad.h"
#include "common/keys.h"
#include "common/mouse.h"
#include "common/play.h"
#include "common/settings.h"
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
constexpr uint32_t kSpinStepMs = 16;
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

// (out cosine, out direction, stick): how far a stick spun since the last call. More steps in a spin add up to less,
// so guns turned slower at high frame rates; steps are taken 60 times a second
PPC_FUNC(sub_8250C6D8) {
    static uint32_t waited[2];
    uint32_t& ms = waited[uint32_t(ctx.r[5])];
    ms += R32(kFrameMs);
    if (ms < kSpinStepMs) return;
    ms = std::min(ms - kSpinStepMs, kSpinStepMs);
    __imp__sub_8250C6D8(ctx, base);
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
