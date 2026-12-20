// Call of Duty 2's mouse look, which the console version lost: it runs after the right stick's on the same angles.
#include <algorithm>
#include <bit>
#include <cfloat>
#include <cmath>

#include "common/image.h"
#include "common/keys.h"
#include "common/mouse.h"
#include "common/play.h"
#include "common/settings.h"
#include "xdk/hle.h"

using kernel::R32;
using kernel::R8;
using kernel::W32;
using kernel::W8;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_StickLook));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_AimAssist));

namespace {

using namespace cod3;

// Client
constexpr uint32_t kMoveFlags = 76;
constexpr uint32_t kFrozen = 0x4000;
constexpr uint32_t kMoveState = ByImage(0x518, 0x538);
constexpr uint32_t kStateCranking = 5;  // guns turned by swirling the sticks
constexpr uint32_t kSensitivityScale = ByImage(0x1640, 0x660);  // the zoom's
constexpr uint32_t kMaxPitchRate = kSensitivityScale + 4;  // degrees a second, 0 for none
constexpr uint32_t kMaxYawRate = kSensitivityScale + 8;
constexpr uint32_t kPitch = ByImage(0x1664, 0x684);
constexpr uint32_t kYaw = kPitch + 4;

constexpr uint32_t kPlayerBody = ByImage(0x210, 0x200);
constexpr uint32_t kCanLook = ByImage(0x820A1170, 0x820B12D8);  // (player)
constexpr uint32_t kFrameMs = ByImage(0x829C41E4, 0x82B40CBC);
constexpr uint32_t kStrafeHeld = ByImage(0x829C8F38, 0x82B53EF0);
constexpr uint32_t kMouseLookHeld = ByImage(0x829C9118, 0x82B540D0);
// multiplayer turns both axes by one
constexpr uint32_t kCrankYawScale = ByImage(0x829C9194, 0x82BCBE90);
constexpr uint32_t kCrankPitchScale = ByImage(0x829C9198, 0x82BCBE90);
constexpr float kCrankLimit = 0.08f;  // a frame's turn
// the option, a byte in each profile: single player's one, multiplayer's four players'
constexpr uint32_t kAimAssist = ByImage(0x82A8E653, 0x82C6B773);
constexpr uint32_t kProfiles = ByImage(1, 4);
constexpr uint32_t kProfileBytes = 0x1B48;

// the command
constexpr uint32_t kForwardMove = 24;
constexpr uint32_t kRightMove = 25;

// m_yaw and m_pitch, m_side and m_forward
constexpr float kDegreesPerCount = 0.022f;
constexpr float kMovePerCount = 0.25f;

bool g_moved = false;

void StoreFloat(uint32_t at, float v) { W32(at, std::bit_cast<uint32_t>(v)); }

void AddMove(uint32_t at, float v) { W8(at, uint8_t(int8_t(std::clamp(float(int8_t(R8(at))) + v, -128.0f, 127.0f)))); }

bool CanLook(PPCContext& ctx) {
    if (!Playing() || Paused() || (R32(Client() + kMoveFlags) & kFrozen)) return false;
    uint32_t player = Player();
    return !player || !R32(player + kPlayerBody) || uint8_t(kernel::CallGuest(ctx, kCanLook, {player}));
}

float Limited(float turn, float limit) { return limit > 0 ? std::clamp(turn, -limit, limit) : turn; }

// the most an axis turns this frame, 0 for no limit
float TurnLimit(uint32_t rate, uint32_t crank_scale) {
    if (R32(Client() + kMoveState) == kStateCranking) return std::max(kCrankLimit * std::abs(GF(crank_scale)), FLT_MIN);
    return GF(Client() + rate) * float(R32(kFrameMs)) * 0.001f;
}

Motion Smoothed(Motion now) {
    static Motion last;
    Motion out = now;
    if (Get().smooth_mouse) out = {(now.x + last.x) * 0.5f, (now.y + last.y) * 0.5f};
    last = now;
    return out;
}

void Look(PPCContext& ctx, uint32_t command) {
    if (InBattleAction() && !ReturningGrenade()) return;  // its sticks take the motion (key_pad.cpp)
    Motion m = TakeMotion();
    if (!CanLook(ctx)) m = {};
    m = Smoothed(m);
    g_moved = m.x != 0 || m.y != 0;
    if (!g_moved) return;
    uint32_t client = Client();
    float scale = Get().mouse_sensitivity * GF(client + kSensitivityScale);
    float x = m.x * scale;
    float y = m.y * scale;
    bool strafe = R32(kStrafeHeld);
    if (strafe) {
        AddMove(command + kRightMove, x * kMovePerCount);
    } else {
        float turn = Limited(x * kDegreesPerCount, TurnLimit(kMaxYawRate, kCrankYawScale));
        StoreFloat(client + kYaw, GF(client + kYaw) - turn);
    }
    if (strafe || !(Get().free_look || R32(kMouseLookHeld))) {
        AddMove(command + kForwardMove, -y * kMovePerCount);
    } else {
        float turn = Limited(y * kDegreesPerCount, TurnLimit(kMaxPitchRate, kCrankPitchScale));
        StoreFloat(client + kPitch, GF(client + kPitch) + (Get().invert_mouse ? -turn : turn));
    }
}

}  // namespace

bool cod3::MouseMoved() { return g_moved; }

// (command): the sticks' look and move
PPC_FUNC(GUEST(Game_StickLook)) {
    uint32_t command = uint32_t(ctx.r[3]);
    GUEST_ORIG(Game_StickLook)(ctx, base);
    Look(ctx, command);
}

// the aim assist, off on the mouse as its option would
PPC_FUNC(GUEST(Game_AimAssist)) {
    uint8_t options[kProfiles];
    for (uint32_t i = 0; i < kProfiles; i++) {
        options[i] = R8(kAimAssist + i * kProfileBytes);
        if (keys::KbmActive()) W8(kAimAssist + i * kProfileBytes, 0);
    }
    GUEST_ORIG(Game_AimAssist)(ctx, base);
    for (uint32_t i = 0; i < kProfiles; i++) W8(kAimAssist + i * kProfileBytes, options[i]);
}
