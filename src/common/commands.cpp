// The binds run the game's own console commands, which it kept from the PC with all of Call of Duty 2's actions.
#include <string>

#include "common/console.h"
#include "common/image.h"
#include "common/key_pad.h"
#include "common/keys.h"
#include "common/menu.h"
#include "common/mouse.h"
#include "common/play.h"
#include "common/screenshot.h"
#include "common/settings.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(GUEST_ORIG(Game_BuildCommand));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_UseHeld));

namespace {

using namespace cod3;

// each action's console command; one starting with + has a - twin for the key's release
constexpr const char* kCommands[keys::kActionCount] = {
    "+lookup",
    "+lookdown",
    "+mlook",
    "centerview",
    "+forward",
    "+back",
    "+moveleft",
    "+moveright",
    "+leanleft",
    "+leanright",
    "+gostand",
    "gocrouch",
    "goprone",
    "+moveup",
    "lowerstance",
    "raisestance",
    "togglecrouch",
    "toggleprone",
    "+movedown",
    "+prone",
    "+left",
    "+right",
    "+strafe",
    "+sprint",  // a stub in single player till sprint.cpp
    "+attack",
    "toggle cl_run",  // toggleads by its old name
    "+speed",
    "weapnext",
    "+reload",
    "+grenadeattack",
    kMultiplayer ? "+class" : "+smokegrenade",  // as its controller layouts, none has +smokegrenade
    "+binoculars",
    "+melee",  // and +holdbreath, as +melee_breath
    "+melee",
    "+holdbreath",
    nullptr,  // +scores, its menu reads the controller's Back (key_pad.cpp)
    "+activate",
    nullptr,  // the console, opened by the host (common/console.cpp)
    nullptr,  // taken by the host (common/screenshot.cpp)
};

constexpr uint32_t kFirstKeyNumber = 300;  // past the game's own, a command tells its two keys apart by them
constexpr uint32_t kFreeLook = ByImage(0x829C91F0, 0x82B57824);  // dvar pointer
constexpr uint32_t kDvarValue = 0x20;
constexpr uint32_t kUseHoldTime = ByImage(0x829B7ABC, 0x82B33DFC);  // g_useholdtime in ms, 250 from the configs
constexpr uint32_t kBinocularFlags = 0x82A578F4;  // single player's
constexpr uint32_t kBinocularsUp = 2;

// the console's commands, each {next, name, kind, handler of (key number, time)} (8246CAA0)
constexpr uint32_t kCommandList = ByImage(0x829EBA10, 0x82B8CC88);
constexpr uint32_t kCommandName = 0x04;
constexpr uint32_t kCommandHandler = 0x0C;

// by name, so every release finds its own; 0 when the game has none
uint32_t Handler(const std::string& name) {
    for (uint32_t c = kernel::R32(kCommandList); c; c = kernel::R32(c)) {
        auto text = reinterpret_cast<const char*>(kernel::HostPtr(kernel::R32(c + kCommandName)));
        if (name == text) return kernel::R32(c + kCommandHandler);
    }
    return 0;
}

void Run(PPCContext& ctx, const char* command, uint32_t key, bool down) {
    if (!command || (!down && command[0] != '+')) return;
    std::string name = command;
    if (!down) name[0] = '-';
    if (uint32_t handler = Handler(name)) kernel::CallGuest(ctx, handler, {key, 0});
}

void Send(PPCContext& ctx, int action, int slot, bool down) {
    uint32_t key = kFirstKeyNumber + uint32_t(action * keys::kSlots + slot);
    // a press raises or lowers the binoculars, as in Call of Duty 2; multiplayer's command toggles them itself
    bool raised = action == keys::kBinoculars && !kMultiplayer && kernel::R32(kBinocularFlags) & kBinocularsUp;
    if (raised) {
        if (!down) return;
        down = false;
    }
    Run(ctx, kCommands[action], key, down);
    if (action == keys::kMeleeBreath) Run(ctx, kCommands[keys::kHoldBreath], key, down);
    if (down) keys::NoteKbm(true);
}

// the vehicles' cameras take these from the controller (key_pad.cpp)
bool CameraAction(int action) {
    return action == keys::kMelee || action == keys::kMeleeBreath || action == keys::kFrag || action == keys::kSmoke;
}

void RunWheel(PPCContext& ctx) {
    int notches = TakeWheel();
    uint8_t vk = notches > 0 ? keys::kWheelUp : keys::kWheelDown;
    for (int n = notches > 0 ? notches : -notches; n > 0; n--) {
        for (int i = 0; i < keys::kActionCount * keys::kSlots; i++) {
            int action = i / keys::kSlots;
            int slot = i % keys::kSlots;
            if (keys::Key(action, slot) != vk) continue;
            Send(ctx, action, slot, true);
            Send(ctx, action, slot, false);
        }
    }
}

void RunBinds(PPCContext& ctx) {
    static bool held[keys::kActionCount][keys::kSlots];
    bool playing = Playing();
    UpdateScreenshotKey(playing);
    UpdateKeyMode(playing);
    if (playing) NotePlay();
    kernel::W32(kernel::R32(kFreeLook) + kDvarValue, Get().free_look);
    bool listen = playing && !InBattleAction();
    bool driving = Driving();
    for (int action = 0; action < keys::kActionCount; action++) {
        bool runs = listen && !(driving && CameraAction(action));
        for (int slot = 0; slot < keys::kSlots; slot++) {
            bool down = runs && keys::Down(keys::Key(action, slot));
            if (down == held[action][slot]) continue;
            held[action][slot] = down;
            Send(ctx, action, slot, down);
        }
    }
    if (listen && !MenuOpen() && !console::Open()) RunWheel(ctx);
}

}  // namespace

// (command out): builds the frame's command from the buttons
PPC_FUNC(GUEST(Game_BuildCommand)) {
    if (KeyboardClient()) RunBinds(ctx);
    GUEST_ORIG(Game_BuildCommand)(ctx, base);
}

// (player): use held on something, acts once it was held long enough; a key acts at once
PPC_FUNC(GUEST(Game_UseHeld)) {
    uint32_t hold = kernel::R32(kUseHoldTime);
    if (keys::KbmActive()) kernel::W32(kUseHoldTime, 0);
    GUEST_ORIG(Game_UseHeld)(ctx, base);
    kernel::W32(kUseHoldTime, hold);
}
