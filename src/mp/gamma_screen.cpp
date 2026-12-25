// The gamma screen's bar from the keyboard, which only the left stick moves in multiplayer
#include "common/key_pad.h"
#include "common/keys.h"
#include "common/win32.h"
#include "xdk/hle.h"

using namespace cod3;

namespace {

constexpr double kFullStick = 127;

}  // namespace

// f12: the stick, left negative
void GammaKeys(PPCContext& ctx, uint8_t*) {
    float push = MoveKeys().x + float(keys::Down(VK_RIGHT) - keys::Down(VK_LEFT));
    if (push != 0) ctx.f[12] = push > 0 ? kFullStick : -kFullStick;
}
