// The binds run the game's own console commands, which it kept from the PC with all of Call of Duty 2's actions.
#include "common/console.h"
#include "common/image.h"
#include "common/key_pad.h"
#include "common/keys.h"
#include "common/menu.h"
#include "common/mouse.h"
#include "common/play.h"
#include "common/settings.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(GUEST_ORIG(Game_BuildCommand));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_UseHeld));

namespace {

using namespace cod3;

// handlers of (key number, time), up 0 for a command without one
struct Command {
    uint32_t down;
    uint32_t up;
};
// each action's command in default.xex, then in codmp_xenonf.xex
struct ImageCommands {
    Command single;
    Command multi;
};
constexpr ImageCommands kCommands[keys::kActionCount] = {
    {{0x8250CBC8, 0x8250BA98}, {0x82527568, 0x825259E8}},  // +lookup
    {{0x8250CBB0, 0x8250BA80}, {0x82527550, 0x825259D0}},  // +lookdown
    {{0x8250A1E0, 0x8250A1B0}, {0x82523640, 0x825235D0}},  // +mlook
    {{0x82509FC8, 0}, {0x825233D0, 0}},                    // centerview
    {{0x8250CBF8, 0x8250BAC8}, {0x82527598, 0x82525A18}},  // +forward
    {{0x8250CBE0, 0x8250BAB0}, {0x82527580, 0x82525A00}},  // +back
    {{0x8250CB98, 0x8250BA68}, {0x82527538, 0x825259B8}},  // +moveleft
    {{0x8250CB80, 0x8250BA50}, {0x82527520, 0x825259A0}},  // +moveright
    {{0x8250CA38, 0x8250B960}, {0x82527448, 0x825258B0}},  // +leanleft
    {{0x8250CA20, 0x8250B948}, {0x82527430, 0x82525898}},  // +leanright
    {{0x8250C978, 0x8250B908}, {0x825272D8, 0x825257D0}},  // +gostand
    {{0x8250DF50, 0}, {0x82523088, 0}},                    // gocrouch
    {{0x8250DFC0, 0}, {0x82523110, 0}},                    // goprone
    {{0x8250E300, 0x8250BB10}, {0x82527650, 0x82525AD0}},  // +moveup
    {{0x8250E238, 0}, {0x82523328, 0}},                    // lowerstance
    {{0x8250E170, 0}, {0x825232C8, 0}},                    // raisestance
    {{0x8250E0D0, 0}, {0x82523230, 0}},                    // togglecrouch
    {{0x8250E030, 0}, {0x82523198, 0}},                    // toggleprone
    {{0x8250E9A0, 0x8250E930}, {0x825275E0, 0x82525A60}},  // +movedown
    {{0x8250E8C0, 0x8250E850}, {0x825273C0, 0x82525828}},  // +prone
    {{0x8250CC28, 0x8250BAF8}, {0x825275C8, 0x82525A48}},  // +left
    {{0x8250CC10, 0x8250BAE0}, {0x825275B0, 0x82525A30}},  // +right
    {{0x8250CB50, 0x8250BA20}, {0x825274F0, 0x82525970}},  // +strafe
    {{0x8250A030, 0x8250A028}, {0x825273A8, 0x82525810}},  // +sprint, a stub in single player till sprint.cpp
    {{0x8250CB18, 0x8250BA08}, {0x8252C090, 0x82525958}},  // +attack
    {{0x8250A048, 0}, {0x82523420, 0}},                    // toggle cl_run, toggleads by its old name
    {{0x8250CB68, 0x8250BA38}, {0x82527508, 0x82525988}},  // +speed
    {{0x8243E050, 0}, {0x82458198, 0}},                    // weapnext
    {{0x8250CA50, 0x8250B978}, {0x82527460, 0x825258C8}},  // +reload
    {{0x8250D978, 0x8250C8B0}, {0x8252BC78, 0x82527210}},  // +grenadeattack
    {{0x8250DA90, 0x8250C908}, {0x8252BEA8, 0x82527268}},  // +smokegrenade
    {{0x8250CDB0, 0x8250CD68}, {0x8252BF60, 0x82528778}},  // +binoculars
    {{0x8250CAE8, 0x8250B9D8}, {0x825274C0, 0x82525928}},  // +melee, and +holdbreath, as +melee_breath
    {{0x8250CAE8, 0x8250B9D8}, {0x825274C0, 0x82525928}},  // +melee
    {{0x8250CD30, 0x8250CCF8}, {0x82528738, 0x825286F8}},  // +holdbreath
    {},                                                    // +scores, its menu reads the controller's Back (key_pad.cpp)
    {{0x8250CAD0, 0x8250B9C0}, {0x825274A8, 0x82525910}},  // +activate
    {},                                                    // the console, opened by the host (common/console.cpp)
};

constexpr uint32_t kFirstKeyNumber = 300;  // past the game's own, a command tells its two keys apart by them
constexpr uint32_t kFreeLook = ByImage(0x829C91F0, 0x82B57824);  // dvar pointer
constexpr uint32_t kDvarValue = 0x20;
constexpr uint32_t kUseHoldTime = ByImage(0x829B7ABC, 0x82B33DFC);  // g_useholdtime in ms, 250 from the configs
constexpr uint32_t kBinocularFlags = 0x82A578F4;  // single player's
constexpr uint32_t kBinocularsUp = 2;

const Command& CommandOf(int action) { return kMultiplayer ? kCommands[action].multi : kCommands[action].single; }

void Run(PPCContext& ctx, const Command& command, uint32_t key, bool down) {
    uint32_t handler = down ? command.down : command.up;
    if (handler) kernel::CallGuest(ctx, handler, {key, 0});
}

void Send(PPCContext& ctx, int action, int slot, bool down) {
    uint32_t key = kFirstKeyNumber + uint32_t(action * keys::kSlots + slot);
    // a press raises or lowers the binoculars, as in Call of Duty 2; multiplayer's command toggles them itself
    bool raised = action == keys::kBinoculars && !kMultiplayer && kernel::R32(kBinocularFlags) & kBinocularsUp;
    if (raised) {
        if (!down) return;
        down = false;
    }
    Run(ctx, CommandOf(action), key, down);
    if (action == keys::kMeleeBreath) Run(ctx, CommandOf(keys::kHoldBreath), key, down);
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
