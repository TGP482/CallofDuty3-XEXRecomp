#include "common/play.h"

#include <atomic>
#include <chrono>
#include <cstring>

#include "kernel/kernel.h"

using kernel::R32;
using kernel::R8;

namespace cod3 {

namespace {

constexpr uint32_t kClientIndex = 0x82A2A1C8;
constexpr uint32_t kClients = 0x82A57900;
constexpr uint32_t kClientBytes = 7280;
constexpr uint32_t kClientCutscene = 5748;

constexpr uint32_t kState = 0x829C3F08;
constexpr uint32_t kStateLevel = 2;
constexpr uint32_t kStateCinematic = 3;  // and 4
constexpr uint32_t kKeyCatchers = 0x829C3F0C;
constexpr uint32_t kCatchMenu = 2;
constexpr uint32_t kPaused = 0x82A90A6A;  // a byte per client

// FEMenuSystem
constexpr uint32_t kFrontEnd = 0x82A8DF48;
constexpr uint32_t kInGameMenus = 0x82A8DF4C;
constexpr uint32_t kMenuList = 0x04;
constexpr uint32_t kMenuIndex = 0x0C;
constexpr uint32_t kMenuShown = 0x1C;  // a byte per client
constexpr uint32_t kObjectiveMenu = 3;  // shown over the game, which goes on
constexpr uint32_t kTitleMenu = 0x82071724;  // vtable

constexpr uint32_t kActions = 0x82A59DA0;  // a pointer per client
constexpr uint32_t kActionState = 0x04;
constexpr uint32_t kStateKeyDown = 0x14;  // vtable slot
constexpr uint32_t kKeyDownNone = 0x820A5070;  // takes no keys, as the vehicles' state

constexpr uint32_t kKeyTable = 0x82A59570;
constexpr uint32_t kKeyTableBytes = 2052;
constexpr uint32_t kKeyBytes = 8;
constexpr uint32_t kKeyBinding = 0x04;
constexpr uint32_t kKeyLeftTrigger = 0xCF + 9;

constexpr uint64_t kDrivingMs = 250;
std::atomic<uint64_t> g_driving_ms{0};

uint64_t NowMs() {
    auto since = std::chrono::steady_clock::now().time_since_epoch();
    return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(since).count());
}

bool MenuOnScreen() {
    uint32_t menus = R32(kInGameMenus);
    if (menus && R8(menus + kMenuShown + ClientIndex())) return R32(menus + kMenuIndex) != kObjectiveMenu;
    return R32(kKeyCatchers) & kCatchMenu;
}

}  // namespace

uint32_t ClientIndex() { return R32(kClientIndex); }

uint32_t Client() { return kClients + ClientIndex() * kClientBytes; }

bool Playing() { return R32(kState) == kStateLevel && !MenuOnScreen() && !InCinematic(); }

bool Paused() { return R8(kPaused + ClientIndex()); }

bool InCinematic() {
    uint32_t state = R32(kState);
    if (state == kStateLevel) return !MenuOnScreen() && R32(Client() + kClientCutscene);
    return state == kStateCinematic || state == kStateCinematic + 1;
}

bool AtTitle() {
    uint32_t menus = R32(kFrontEnd);
    if (!menus || !R32(menus + kMenuList)) return false;
    uint32_t menu = R32(R32(menus + kMenuList) + R32(menus + kMenuIndex) * 4);
    return menu && R32(menu) == kTitleMenu;
}

bool InBattleAction() {
    uint32_t actions = R32(kActions + ClientIndex() * 4);
    uint32_t state = actions ? R32(actions + kActionState) : 0;
    return state && R32(R32(state) + kStateKeyDown) != kKeyDownNone;
}

bool AttackOnLeft() {
    uint32_t key = kKeyTable + ClientIndex() * kKeyTableBytes + kKeyLeftTrigger * kKeyBytes;
    uint32_t binding = R32(key + kKeyBinding);
    return binding && !std::strcmp(reinterpret_cast<const char*>(kernel::HostPtr(binding)), "+attack");
}

bool Driving() { return NowMs() - g_driving_ms < kDrivingMs; }

void NoteDriving() { g_driving_ms = NowMs(); }

}  // namespace cod3
