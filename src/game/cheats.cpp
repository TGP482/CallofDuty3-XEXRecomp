#include "common/cheats.h"

#include <atomic>

#include "common/play.h"
#include "common/settings.h"
#include "xdk/hle.h"

using kernel::R32;
using kernel::W32;
using kernel::W8;

PPC_EXTERN_FUNC(__imp__sub_82511168);

namespace {

using namespace cod3;

constexpr uint32_t kLevel = 0x82A8E628;       // the one being played
constexpr uint32_t kToMainMenu = 0x829EADBA;  // a byte, where the restart goes
constexpr uint32_t kRestart = 0x82514710;     // (): the game starts anew for each level, as between two missions

constexpr uint32_t kPlayerFlags = 632;
constexpr uint32_t kGodMode = 1;
constexpr uint32_t kGodModeOn = 0x82A2A0CA;   // a byte, for tanks and struggles
constexpr uint32_t kFreeShots = 0x82A2A2E6;   // a byte, shots and grenades use no ammo

std::atomic<int> g_level{-1};
std::atomic<bool> g_can_load{false};

void LoadPicked(PPCContext& ctx) {
    g_can_load = PastTitle();
    int level = g_level.exchange(-1);
    if (level < 0 || !g_can_load) return;
    W32(kLevel, uint32_t(level));
    W8(kToMainMenu, 0);
    kernel::CallGuest(ctx, kRestart, {});
}

void ApplyInvincibility() {
    static bool applied = false;
    bool on = Get().invincibility;
    uint32_t player = on || applied ? Player() : 0;
    if (!player) return;
    uint32_t flags = R32(player + kPlayerFlags);
    W32(player + kPlayerFlags, on ? flags | kGodMode : flags & ~kGodMode);
    W8(kGodModeOn, on);
    applied = on;
}

}  // namespace

bool cod3::CanLoadLevel() { return g_can_load; }

void cod3::LoadLevel(int level) { g_level = level; }

// (seconds): the menus' frame, also with none open
PPC_FUNC(sub_82511168) {
    LoadPicked(ctx);
    if (Playing()) ApplyInvincibility();
    W8(kFreeShots, Get().infinite_ammo);
    __imp__sub_82511168(ctx, base);
}
