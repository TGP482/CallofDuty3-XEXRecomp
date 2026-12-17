#include "common/prompts.h"

#include <iterator>
#include <regex>
#include <string_view>

#include "common/keys.h"

namespace cod3 {

namespace {

struct Command {
    const char* name;
    keys::Action actions[3];  // the first with a key is shown, the last repeats
    bool held = false;        // HOLD_ stays a hold on the keyboard
};
constexpr Command kCommands[] = {
    {"USE", {keys::kUse, keys::kUse, keys::kUse}},
    {"ACTIVATE", {keys::kUse, keys::kUse, keys::kUse}},
    {"AIM", {keys::kToggleAim, keys::kAim, keys::kAim}},
    {"TOGGLE_AIM", {keys::kToggleAim, keys::kAim, keys::kAim}},
    {"RELOAD", {keys::kReload, keys::kReload, keys::kReload}},
    {"ATTACK", {keys::kAttack, keys::kAttack, keys::kAttack}},
    {"MELEE", {keys::kMeleeBreath, keys::kMelee, keys::kMelee}},
    {"GRENADE", {keys::kFrag, keys::kFrag, keys::kFrag}},
    {"SMOKEGRENADE", {keys::kSmoke, keys::kSmoke, keys::kSmoke}},
    {"BINOCS", {keys::kBinoculars, keys::kBinoculars, keys::kBinoculars}},
    {"STANCE_UP", {keys::kStandJump, keys::kJumpStanceUp, keys::kStanceUp}},
    {"STANCE_DOWN", {keys::kGoToCrouch, keys::kToggleCrouch, keys::kCrouch}},
    {"HOLD_STANCE_DOWN", {keys::kGoToProne, keys::kToggleProne, keys::kProne}},
    {"WEAPON_SWAP", {keys::kSwitchWeapon, keys::kSwitchWeapon, keys::kSwitchWeapon}},
    {"LEAN_LEFT", {keys::kLeanLeft, keys::kLeanLeft, keys::kLeanLeft}},
    {"LEAN_RIGHT", {keys::kLeanRight, keys::kLeanRight, keys::kLeanRight}},
    {"SELECT", {keys::kScores, keys::kScores, keys::kScores}, true},
    {"COAXIAL", {keys::kSmoke, keys::kSmoke, keys::kSmoke}, true},
    {"ALIGNTURRET", {keys::kToggleAim, keys::kAim, keys::kAim}, true},
    {"GAS", {keys::kForward, keys::kForward, keys::kForward}},
    {"HANDBRAKE", {keys::kStandJump, keys::kStandJump, keys::kStandJump}},
    {"REVERSE", {keys::kBackpedal, keys::kBackpedal, keys::kBackpedal}},
};

// the game's wording and Call of Duty 2's, in this order
struct Phrase {
    const char* from;
    const char* to;
};
constexpr Phrase kPhrases[] = {
    {"_NOLEGACY]", "]"},
    {"[USE_LEFT_STICK] to move.", "[USE_LEFT_STICK] together to move around."},
    {"[USE_RIGHT_STICK] to look around.", "[USE_RIGHT_STICK] to turn and look around."},
    {"to melee.", "to do a melee attack."},
    {"to Melee.", "to do a melee attack."},
    {"to switch to the binoculars", "to use your binoculars"},
    {"to use the binoculars", "to use your binoculars"},
    {"to pickup ", "to pick up "},
};

// what a controller picture is on the keyboard
struct Icon {
    const char* name;
    const char* menu;     // keys that work the menus (key_pad.cpp), null where only battle has one
    keys::Action battle;  // the action that presses the button there
};
constexpr Icon kIcons[] = {
    {"cross", "[Enter]", keys::kStandJump},
    {"circle", "[Escape]", keys::kGoToCrouch},
    {"square", "[Del]", keys::kUse},
    {"triangle", "[Tab]", keys::kSwitchWeapon},
    {"r1", nullptr, keys::kAttack},
    {"l1", nullptr, keys::kToggleAim},
    {"r2", nullptr, keys::kFrag},
    {"l2", nullptr, keys::kSmoke},
    {"r3", nullptr, keys::kMeleeBreath},
    {"l3", nullptr, keys::kBinoculars},
    {"forward", "[Up Arrow]", keys::kForward},
    {"back", "[Down Arrow]", keys::kBackpedal},
    {"left", "[Left Arrow]", keys::kMoveLeft},
    {"right", "[Right Arrow]", keys::kMoveRight},
    {"select", nullptr, keys::kScores},
};
constexpr Phrase kMenuIcons[] = {
    {"start", "[Space]"},
    {"menu_back", "[Escape]"},
    {"not_menu_back", "[Escape]"},
    {"both_lr", "[Left Arrow] [Right Arrow]"},
    {"updown", "[Up Arrow] [Down Arrow]"},
    {"navig_all", "[Arrow Keys]"},
    {"lstick", "[Arrow Keys]"},
    {"rstick", "[MOUSE]"},
};

bool Bound(keys::Action action) { return keys::Key(action, 0) || keys::Key(action, 1); }

// [1 or 2], as Call of Duty 2 names an action's keys
std::string Keys(keys::Action action) {
    std::string first = keys::KeyLabel(keys::Key(action, 0));
    std::string second = keys::KeyLabel(keys::Key(action, 1));
    if (first.empty()) first.swap(second);
    if (first.empty()) return "[Unbound]";
    return second.empty() ? "[" + first + "]" : "[" + first + " or " + second + "]";
}

std::string Keys(const Command& command) {
    for (keys::Action action : command.actions)
        if (Bound(action)) return Keys(action);
    return Keys(command.actions[0]);
}

std::string MoveKeys() {
    return Keys(keys::kForward) + ", " + Keys(keys::kMoveLeft) + ", " + Keys(keys::kBackpedal) + ", " +
           Keys(keys::kMoveRight);
}

void Replace(std::string& text, std::string_view from, std::string_view to) {
    for (size_t at = 0; (at = text.find(from, at)) != std::string::npos; at += to.size())
        text.replace(at, from.size(), to);
}

bool TakePrefix(std::string_view& name, std::string_view prefix) {
    if (!name.starts_with(prefix)) return false;
    name.remove_prefix(prefix.size());
    return true;
}

// a name between brackets; "" for one that is no command
std::string KeyCommand(std::string_view name) {
    if (name == "USE_LEFT_STICK") return "Use " + MoveKeys();
    if (name == "USE_RIGHT_STICK") return "Use the [MOUSE]";
    if (name == "USE_BOTH_STICKS") return "Use " + MoveKeys() + " and the [MOUSE]";
    bool prone = name == "HOLD_STANCE_DOWN";
    bool hold = !prone && TakePrefix(name, "HOLD_");
    bool verb = TakePrefix(name, "PRESS_") || TakePrefix(name, "VERB_") || hold || prone;
    for (const Command& c : kCommands) {
        if (name != c.name) continue;
        // aim is a hold only without a toggle
        bool aim_held = c.actions[0] == keys::kToggleAim && !Bound(keys::kToggleAim);
        std::string out = !verb ? "" : (hold && c.held) || aim_held ? "Hold " : "Press ";
        if (verb && c.actions[0] == keys::kUse) out += "USE ";
        return out + Keys(c);
    }
    return {};
}

const char* AimPhrase() {
    return Bound(keys::kToggleAim) ? "to aim down the sight. To stop, press it again." : "to aim down your sight.";
}

}  // namespace

std::string KeyPrompts(std::string text) {
    if (text.find('[') == std::string::npos) return text;
    static const std::regex kHoldWords(R"((?:Press|Pull) and hold \[([A-Z_]+)\])");
    static const std::regex kUseWords(R"((?:Press|Hold) \[(USE|ACTIVATE)\])");
    static const std::regex kSwap(R"(\[HOLD_USE\] to swap .* for )");
    static const std::regex kPickUp(R"(\[HOLD_USE\] +to pick up the (?=[A-Z0-9]))");  // a weapon's name
    for (const Phrase& p : kPhrases) Replace(text, p.from, p.to);
    Replace(text, "to aim down the weapon sights.", AimPhrase());
    text = std::regex_replace(text, kHoldWords, "[HOLD_$1]");
    text = std::regex_replace(text, kUseWords, "[PRESS_$1]");
    text = std::regex_replace(text, kSwap, "[HOLD_USE] to swap for ");
    text = std::regex_replace(text, kPickUp, "[HOLD_USE] to pick up ");
    std::string out;
    size_t at = 0;
    for (size_t open; (open = text.find('[', at)) != std::string::npos;) {
        size_t close = text.find(']', open);
        if (close == std::string::npos) break;
        std::string name = text.substr(open + 1, close - open - 1);
        std::string command = KeyCommand(name);
        out += text.substr(at, open - at) + (command.empty() ? "[" + name + "]" : command);
        at = close + 1;
    }
    return out + text.substr(at);
}

std::string KeyIcons(std::string text, bool battle) {
    Replace(text, "Pull ~", "Press ~");
    std::string out;
    size_t at = 0;
    for (size_t tilde; (tilde = text.find('~', at)) != std::string::npos;) {
        size_t end = text.find_first_not_of("abcdefghijklmnopqrstuvwxyz_0123456789", tilde + 1);
        if (end == std::string::npos) end = text.size();
        std::string_view name = std::string_view(text).substr(tilde + 1, end - tilde - 1);
        std::string key = text.substr(tilde, end - tilde);
        for (const Icon& i : kIcons)
            if (name == i.name) key = battle || !i.menu ? Keys(i.battle) : i.menu;
        for (const Phrase& i : kMenuIcons)
            if (name == i.from) key = i.to;
        out += text.substr(at, tilde - at) + key;
        at = end;
    }
    return out + text.substr(at);
}

}  // namespace cod3
