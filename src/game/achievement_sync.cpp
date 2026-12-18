// The save keeps a mask of the achievements the game awarded, which it awards again on loading and at each level's
// start. Loading keeps only those still unlocked, so a reset is not undone by an older save.
#include "common/achievement_sync.h"

#include <vector>

#include "xam/xam.h"
#include "xdk/hle.h"

using kernel::R32;

PPC_EXTERN_FUNC(__imp__sub_823FA528);
PPC_EXTERN_FUNC(__imp__sub_823FD260);

namespace {

// rows of {id, name, mask bit}, ended by id 0
constexpr uint32_t kAwards = 0x825CC7A0;
constexpr uint32_t kAwardBytes = 44;
constexpr uint32_t kAwardBit = 40;
constexpr uint32_t kAwardedMask = 0x82A8E7A4;

bool g_loading = false;

uint32_t UnlockedMask() {
    std::vector<xam::Achievement> all = xam::Achievements();
    uint32_t mask = 0;
    for (uint32_t row = kAwards; R32(row); row += kAwardBytes) {
        for (const xam::Achievement& a : all) {
            if (a.id == R32(row) && a.unlocked) mask |= R32(row + kAwardBit);
        }
    }
    return mask;
}

}  // namespace

void cod3::ForgetAwardedAchievements() { kernel::W32(kAwardedMask, 0); }

// (save): the player's progress loaded
PPC_FUNC(sub_823FD260) {
    g_loading = true;
    __imp__sub_823FD260(ctx, base);
    g_loading = false;
}

// (player, mask): awards each achievement in the mask
PPC_FUNC(sub_823FA528) {
    if (g_loading) {
        uint32_t mask = uint32_t(ctx.r[4]) & UnlockedMask();
        ctx.r[4] = mask;
        kernel::W32(kAwardedMask, mask);
    }
    __imp__sub_823FA528(ctx, base);
}
