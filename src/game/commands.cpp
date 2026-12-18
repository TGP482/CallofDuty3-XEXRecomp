// The binds run the game's own console commands, which it kept from the PC with all of Call of Duty 2's actions.
#include "common/console.h"
#include "common/key_pad.h"
#include "common/keys.h"
#include "common/menu.h"
#include "common/mouse.h"
#include "common/play.h"
#include "common/settings.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(__imp__sub_82510748);
PPC_EXTERN_FUNC(__imp__sub_8254A460);

namespace {

using namespace cod3;

// handlers of (key number, time), up 0 for a command without one
struct Command {
    uint32_t down;
    uint32_t up;
};
constexpr Command kMeleeCommand{0x8250CAE8, 0x8250B9D8};
constexpr Command kHoldBreathCommand{0x8250CD30, 0x8250CCF8};

constexpr Command kCommands[keys::kActionCount] = {
    {0x8250CBC8, 0x8250BA98},  // +lookup
    {0x8250CBB0, 0x8250BA80},  // +lookdown
    {0x8250A1E0, 0x8250A1B0},  // +mlook
    {0x82509FC8, 0},           // centerview
    {0x8250CBF8, 0x8250BAC8},  // +forward
    {0x8250CBE0, 0x8250BAB0},  // +back
    {0x8250CB98, 0x8250BA68},  // +moveleft
    {0x8250CB80, 0x8250BA50},  // +moveright
    {0x8250CA38, 0x8250B960},  // +leanleft
    {0x8250CA20, 0x8250B948},  // +leanright
    {0x8250C978, 0x8250B908},  // +gostand
    {0x8250DF50, 0},           // gocrouch
    {0x8250DFC0, 0},           // goprone
    {0x8250E300, 0x8250BB10},  // +moveup
    {0x8250E238, 0},           // lowerstance
    {0x8250E170, 0},           // raisestance
    {0x8250E0D0, 0},           // togglecrouch
    {0x8250E030, 0},           // toggleprone
    {0x8250E9A0, 0x8250E930},  // +movedown
    {0x8250E8C0, 0x8250E850},  // +prone
    {0x8250CC28, 0x8250BAF8},  // +left
    {0x8250CC10, 0x8250BAE0},  // +right
    {0x8250CB50, 0x8250BA20},  // +strafe
    {0x8250A030, 0x8250A028},  // +sprint, a stub till sprint.cpp
    {0x8250CB18, 0x8250BA08},  // +attack
    {0x8250A048, 0},           // toggle cl_run, toggleads by its old name
    {0x8250CB68, 0x8250BA38},  // +speed
    {0x8243E050, 0},           // weapnext
    {0x8250CA50, 0x8250B978},  // +reload
    {0x8250D978, 0x8250C8B0},  // +grenadeattack
    {0x8250DA90, 0x8250C908},  // +smokegrenade
    {0x8250CDB0, 0x8250CD68},  // +binoculars
    kMeleeCommand,             // and kHoldBreathCommand, as +melee_breath
    kMeleeCommand,
    kHoldBreathCommand,
    {0, 0},                    // +scores, its menu reads the controller's Back (key_pad.cpp)
    {0x8250CAD0, 0x8250B9C0},  // +activate
    {0, 0},                    // the console, opened by the host (common/console.cpp)
};

constexpr uint32_t kFirstKeyNumber = 300;  // past the game's own, a command tells its two keys apart by them
constexpr uint32_t kFreeLook = 0x829C91F0;  // dvar pointer
constexpr uint32_t kDvarValue = 0x20;
constexpr uint32_t kUseHoldTime = 0x829B7ABC;  // g_useholdtime in ms, 250 from the controller's configs
constexpr uint32_t kBinocularFlags = 0x82A578F4;
constexpr uint32_t kBinocularsUp = 2;

void Run(PPCContext& ctx, const Command& command, uint32_t key, bool down) {
    uint32_t handler = down ? command.down : command.up;
    if (handler) kernel::CallGuest(ctx, handler, {key, 0});
}

void Send(PPCContext& ctx, int action, int slot, bool down) {
    uint32_t key = kFirstKeyNumber + uint32_t(action * keys::kSlots + slot);
    // a press raises or lowers the binoculars, as in Call of Duty 2; the controller holds them up
    if (action == keys::kBinoculars && kernel::R32(kBinocularFlags) & kBinocularsUp) {
        if (!down) return;
        down = false;
    }
    Run(ctx, kCommands[action], key, down);
    if (action == keys::kMeleeBreath) Run(ctx, kHoldBreathCommand, key, down);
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
PPC_FUNC(sub_82510748) {
    RunBinds(ctx);
    __imp__sub_82510748(ctx, base);
}

// (player): use held on something, acts once it was held long enough; a key acts at once
PPC_FUNC(sub_8254A460) {
    uint32_t hold = kernel::R32(kUseHoldTime);
    if (keys::KbmActive()) kernel::W32(kUseHoldTime, 0);
    __imp__sub_8254A460(ctx, base);
    kernel::W32(kUseHoldTime, hold);
}
