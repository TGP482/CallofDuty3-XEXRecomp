#include "common/play.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <iterator>

#include "common/image.h"
#include "core/input.h"
#include "kernel/kernel.h"

using kernel::R32;
using kernel::R8;

namespace cod3 {

namespace {

constexpr uint32_t kClientIndex = ByImage(0x82A2A1C8, 0x82BCBE9C);
constexpr uint32_t kClients = ByImage(0x82A57900, 0x82C2ECF0);
constexpr uint32_t kClientBytes = ByImage(0x1C70, 0x18D0);
constexpr uint32_t kPlayers = ByImage(0x82A2AB40, 0x82BCC7FC);
// the controller port each client reads, unless one controller drives every client
constexpr uint32_t kClientPorts = ByImage(0x82A98D84, 0x82C7A324);
constexpr uint32_t kClientPortBytes = ByImage(0xBC, 0xC88);
constexpr uint32_t kClientViews = 0x82C7A31C;  // multiplayer's, in the same structs
constexpr uint32_t kPadSystem = ByImage(0x8290A910, 0x82A875A0);  // a pointer
constexpr uint32_t kOnePad = 0x1C;  // a byte
constexpr uint32_t kOnePadPort = 0x18;

constexpr uint32_t kState = ByImage(0x829C3F08, 0x82C2DAC8);
constexpr uint32_t kStateLevel = 2;
constexpr uint32_t kStateCinematic = 3;  // and 4
constexpr uint32_t kKeyCatchers = kState + 4;
constexpr uint32_t kCatchMenu = 2;
constexpr uint32_t kPaused = ByImage(0x82A90A6A, 0x82C73024);  // a byte per client
constexpr uint32_t kMoviePlayer = ByImage(0x82A2A24C, 0x82BCBF28);  // null while no movie plays
constexpr uint32_t kSceneCamera = ByImage(0x829C91A3, 0x82B5544A);  // a byte, a cutscene camera is the view

// FEMenuSystem
constexpr uint32_t kFrontEnd = ByImage(0x82A8DF48, 0x82C6B218);
constexpr uint32_t kInGameMenus = ByImage(0x82A8DF4C, 0x82C6B2CC);  // multiplayer has one for each client
constexpr uint32_t kAfterMatchMenus = 0x82C6B2DC;  // multiplayer's
constexpr uint32_t kMenuList = 0x04;
constexpr uint32_t kMenuIndex = ByImage(0x0C, 0x1C);  // below 0 for none
constexpr uint32_t kMenuShown = ByImage(0x1C, 0x2A);  // a byte, in single player one per client
constexpr uint32_t kObjectiveMenu = ByImage(3, 9);  // or the scoreboard, shown over the game, which goes on
constexpr uint32_t kTitleMenu = ByImage(0x82071724, 0x82083F3C);  // vtable

constexpr uint32_t kActions = ByImage(0x82A59DA0, 0x82C37070);  // a pointer per client
constexpr uint32_t kActionState = 0x04;
constexpr uint32_t kStateKeyDown = 0x14;  // vtable slot
constexpr uint32_t kKeyDownNone = 0x820A5070;  // takes no keys, as the vehicles' state

constexpr uint32_t kGrenadeState = 0x8206CE50;  // InteractStatePickLiveGrenade's vtable
constexpr uint32_t kRowboatState = 0x8206CEB0;  // InteractStateRowboat's vtable
constexpr uint32_t kRowStep = 0x1B4;  // 0 ready, 1 in a stroke, 2 slipped
constexpr uint32_t kRowStroke = 1;
// vtables of InteractStateMortarStart, Idle and Load
constexpr uint32_t kMortarStates[] = {0x8206CDF0, 0x8206CDC0, 0x8206CE20};

constexpr uint32_t kStateButton = 0x20;  // its button prompt, null for none
constexpr uint32_t kButtonKind = 0x04;
constexpr uint32_t kSingleButton = 1;
constexpr uint32_t kButtonIndex = 0x5C;
constexpr uint32_t kButtonNames = 0x825D1268;
constexpr uint32_t kButtonsInTurn = 0x8206C9B8;  // vtable
constexpr uint32_t kStickUpAndDown = 0x8206CA0C;  // vtable
constexpr uint32_t kStickLeftAndRight = 0x8206CA28;  // vtable
constexpr uint32_t kButtonScript = 0x10;
constexpr uint32_t kScriptFirst = 1004;
constexpr uint32_t kScriptSecond = 1008;
constexpr uint32_t kRightTrigger = 8;
constexpr uint32_t kLeftTrigger = 9;

constexpr uint32_t kKeyTable = ByImage(0x82A59570, 0x82C35030);
constexpr uint32_t kKeyTableBytes = 2052;
constexpr uint32_t kKeyBytes = 8;
constexpr uint32_t kKeyBinding = 0x04;
constexpr uint32_t kKeyLeftTrigger = 0xCF + 9;

// single player keeps a flag, multiplayer a dvar
constexpr uint32_t kBinocularFlags = 0x82A578F4;
constexpr uint32_t kBinocularsUp = 2;
constexpr uint32_t kBinocularDvar = 0x82B53DFC;
constexpr uint32_t kDvarValue = 0x20;

constexpr uint64_t kDrivingMs = 250;
std::atomic<uint64_t> g_driving_ms{0};

uint64_t NowMs() {
    auto since = std::chrono::steady_clock::now().time_since_epoch();
    return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(since).count());
}

// what reads the controller over the game, 0 for nothing; multiplayer has none of these actions
uint32_t ActionState() {
    if (kMultiplayer) return 0;
    uint32_t actions = R32(kActions + ClientIndex() * 4);
    return actions ? R32(actions + kActionState) : 0;
}

uint32_t ActionButton() {
    uint32_t state = ActionState();
    return state ? R32(state + kStateButton) : 0;
}

bool MultiplayerMenuOnScreen() {
    uint32_t menus = R32(kInGameMenus + ClientIndex() * 4);
    if (menus && R8(menus + kMenuShown)) return R32(menus + kMenuIndex) != kObjectiveMenu;
    uint32_t after_match = R32(kAfterMatchMenus);
    return after_match && R8(after_match + kMenuShown);
}

bool MenuOnScreen() {
    if (kMultiplayer) return MultiplayerMenuOnScreen();
    uint32_t menus = R32(kInGameMenus);
    if (menus && R8(menus + kMenuShown + ClientIndex())) return R32(menus + kMenuIndex) != kObjectiveMenu;
    return R32(kKeyCatchers) & kCatchMenu;
}

}  // namespace

uint32_t ClientIndex() { return R32(kClientIndex); }

uint32_t Client() { return kClients + ClientIndex() * kClientBytes; }

int ClientPort() {
    uint32_t pads = R32(kPadSystem);
    if (pads && R8(pads + kOnePad)) return int(R32(pads + kOnePadPort));
    return int(R32(kClientPorts + ClientIndex() * kClientPortBytes));
}

int SplitView() { return kMultiplayer ? int(R32(kClientViews + ClientIndex() * kClientPortBytes)) : 0; }

double ViewLeft() { return SplitView() == kQuarters + 1 || SplitView() == kQuarters + 3 ? 320 : 0; }

double ViewWidth() { return SplitView() >= kQuarters ? 320 : 640; }

bool KeyboardClient() { return !kMultiplayer || ClientPort() == input::KeyboardPort(); }

uint32_t Player() { return R32(R32(kPlayers) + (ClientIndex() + 1) * 4); }

bool InLevel() { return R32(kState) == kStateLevel; }

bool Playing() { return InLevel() && !MenuOnScreen() && !InCinematic(); }

bool Paused() { return R8(kPaused + ClientIndex()); }

bool InCinematic() {
    uint32_t state = R32(kState);
    return state == kStateCinematic || state == kStateCinematic + 1;
}

bool MoviePlaying() { return R32(kMoviePlayer) != 0; }

bool AtTitle() {
    uint32_t menus = R32(kFrontEnd);
    if (!menus || !R32(menus + kMenuList) || int32_t(R32(menus + kMenuIndex)) < 0) return false;
    uint32_t menu = R32(R32(menus + kMenuList) + R32(menus + kMenuIndex) * 4);
    return menu && R32(menu) == kTitleMenu;
}

bool PastTitle() {
    if (InLevel()) return true;
    uint32_t menus = R32(kFrontEnd);
    // no menu is shown while a level loads
    return menus && R32(menus + kMenuList) && int32_t(R32(menus + kMenuIndex)) >= 0 && !AtTitle();
}

bool InBattleAction() {
    uint32_t state = ActionState();
    return state && R32(R32(state) + kStateKeyDown) != kKeyDownNone;
}

bool ReturningGrenade() {
    uint32_t state = ActionState();
    return state && R32(state) == kGrenadeState;
}

bool Rowing() {
    uint32_t state = ActionState();
    return state && R32(state) == kRowboatState;
}

bool InStroke() { return Rowing() && R32(ActionState() + kRowStep) == kRowStroke; }

bool AtMortar() {
    uint32_t state = ActionState();
    return state && std::ranges::find(kMortarStates, R32(state)) != std::end(kMortarStates);
}

bool SwingingStick() {
    uint32_t button = ActionButton();
    return button && (R32(button) == kStickUpAndDown || R32(button) == kStickLeftAndRight);
}

bool InCutscene() { return R8(kSceneCamera) && !InBattleAction(); }

const char* BattleButton() {
    uint32_t button = ActionButton();
    if (!button || R32(button + kButtonKind) != kSingleButton) return "";
    uint32_t name = R32(kButtonNames + R32(button + kButtonIndex) * 4);
    return name ? reinterpret_cast<const char*>(kernel::HostPtr(name)) : "";
}

bool BothTriggers() {
    uint32_t button = ActionButton();
    if (!button || R32(button) != kButtonsInTurn) return false;
    uint32_t script = R32(button + kButtonScript);
    uint32_t first = R32(script + kScriptFirst);
    uint32_t second = R32(script + kScriptSecond);
    return (first == kLeftTrigger && second == kRightTrigger) || (first == kRightTrigger && second == kLeftTrigger);
}

bool AttackOnLeft() {
    uint32_t key = kKeyTable + ClientIndex() * kKeyTableBytes + kKeyLeftTrigger * kKeyBytes;
    uint32_t binding = R32(key + kKeyBinding);
    return binding && !std::strcmp(reinterpret_cast<const char*>(kernel::HostPtr(binding)), "+attack");
}

bool BinocularsUp() {
    if (kMultiplayer) return R32(R32(kBinocularDvar) + kDvarValue);
    return R32(kBinocularFlags) & kBinocularsUp;
}

bool Driving() { return NowMs() - g_driving_ms < kDrivingMs; }

void NoteDriving() { g_driving_ms = NowMs(); }

}  // namespace cod3
