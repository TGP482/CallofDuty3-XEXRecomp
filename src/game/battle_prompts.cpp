// The battle actions' prompts in the middle of the screen, such as planting a bomb. The game places each half a
// controller picture left of where it shows, as a lone picture has no width in its layout. The keyboard's words do.
#include "common/keys.h"
#include "common/menu_parts.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

using kernel::CallGuest;
using kernel::R32;
using kernel::R8;
using kernel::W32;

PPC_EXTERN_FUNC(__imp__sub_824C0D78);
PPC_EXTERN_FUNC(__imp__sub_824F8C18);

namespace {

constexpr float kScreenCentre = 320;

// the stick's prompt, a widget
constexpr uint32_t kShown = 0x04;  // a byte
constexpr uint32_t kPictures = 0x08;
constexpr uint32_t kText = 0x24;

// FEText
constexpr uint32_t kTextX = 0x2C;
constexpr uint32_t kTextY = 0x30;
constexpr uint32_t kSetPosition = 0x94;  // vtable slot, (x, y)

// a client's battle actions: where its first two texts go, below 0 for the middle
constexpr uint32_t kFirstX = 0x20C;
constexpr uint32_t kSecondX = 0x210;
// two buttons in turn, and the same 70 apart around the middle
constexpr uint32_t kPairFirst = 270;
constexpr uint32_t kPairSecond = 340;
constexpr uint32_t kCentredFirst = 285;
constexpr uint32_t kCentredSecond = 355;
constexpr uint32_t kMiddle = uint32_t(-1);

void MoveText(PPCContext& ctx, uint32_t text, float x) {
    ctx.f[1] = x;
    ctx.f[2] = GF(text + kTextY);
    cod3::CallSlot(ctx, text, kSetPosition);
}

uint32_t Centred(uint32_t x) {
    if (x == kPairFirst) return kCentredFirst;
    if (x == kPairSecond) return kCentredSecond;
    return kMiddle;
}

}  // namespace

// (widget): draws the stick's prompt and the arrow around it
PPC_FUNC(sub_824C0D78) {
    uint32_t widget = uint32_t(ctx.r[3]);
    bool drawn = R8(widget + kShown) && R32(widget + kPictures);
    if (!drawn || !cod3::keys::KbmActive()) return __imp__sub_824C0D78(ctx, base);
    uint32_t text = R32(widget + kText);
    float x = GF(text + kTextX);
    MoveText(ctx, text, kScreenCentre);
    __imp__sub_824C0D78(ctx, base);
    MoveText(ctx, text, x);
}

// (battle actions): draws their texts
PPC_FUNC(sub_824F8C18) {
    if (!cod3::keys::KbmActive()) return __imp__sub_824F8C18(ctx, base);
    uint32_t actions = uint32_t(ctx.r[3]);
    uint32_t first = R32(actions + kFirstX);
    uint32_t second = R32(actions + kSecondX);
    W32(actions + kFirstX, Centred(first));
    W32(actions + kSecondX, Centred(second));
    __imp__sub_824F8C18(ctx, base);
    W32(actions + kFirstX, first);
    W32(actions + kSecondX, second);
}
