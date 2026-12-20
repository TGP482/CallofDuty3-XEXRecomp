#include "common/prompts.h"

#include <cstring>
#include <iterator>
#include <regex>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "common/keys.h"
#include "common/language.h"
#include "common/translations.h"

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
    {"MOVE_LEFT", {keys::kMoveLeft, keys::kMoveLeft, keys::kMoveLeft}},
    {"MOVE_RIGHT", {keys::kMoveRight, keys::kMoveRight, keys::kMoveRight}},
};

// the game's wording and Call of Duty 2's, in this order
struct Phrase {
    const char* from;
    const char* to;
};
constexpr Phrase kPhrases[] = {
    {"[USE_LEFT_STICK] to move.", "[USE_LEFT_STICK] together to move around."},
    {"[USE_RIGHT_STICK] to look around.", "[USE_RIGHT_STICK] to turn and look around."},
    {"to melee.", "to do a melee attack."},
    {"to Melee.", "to do a melee attack."},
    {"to switch to the binoculars", "to use your binoculars"},
    {"to use the binoculars", "to use your binoculars"},
    {"to pickup ", "to pick up "},
};

// tutorials that name the controller's sticks, in this order
constexpr Phrase kEnglishSticks[] = {
    {"Use the right and left sticks to move and look around.", "[USE_BOTH_STICKS] to move and look around."},
    {"Rotate right stick \nin a half circle to row.", "Move the [MOUSE] \nin a half circle to row."},
    {"Rotate right stick to turn up and down. \n Rotate left stick to turn left and right.",
     "Move the [MOUSE] to turn up, down, left and right."},
    {"Rotate the left stick to move barrel left and right",
     "Hold [MOVE_LEFT] or [MOVE_RIGHT] to move barrel left and right"},
    {"Rotate the right stick to raise and lower barrel", "Move the [MOUSE] in circles to raise and lower barrel"},
    {"Rotate right stick counterclockwise", "Circle the [MOUSE] counterclockwise"},
    {"Rotate right stick clockwise", "Circle the [MOUSE] clockwise"},
    {"Move right stick up and down", "Move the [MOUSE] up and down"},
    {"Toggle right stick left and right", "Move the [MOUSE] left and right"},
    {"Click the right stick to toggle", "Press ~r3 to toggle"},
    {"Press and hold the SELECT button", "Press and hold [SELECT]"},
    {"Press and hold SELECT button", "Press and hold [SELECT]"},
    {"Move both sticks", "[USE_BOTH_STICKS]"},
    {"Move the left stick", "[USE_LEFT_STICK]"},
    {"Move the right stick", "[USE_RIGHT_STICK]"},
};
constexpr Phrase kFrenchSticks[] = {
    {"Orientez les sticks analogiques pour vous déplacer et observer les alentours.",
     "[USE_BOTH_STICKS] pour vous déplacer et observer les alentours."},
    {"le stick analogique droit pour ramer.", "la [SOURIS] pour ramer."},
    {"Faites tourner le stick analogique droit pour monter ou descendre et le stick analogique gauche pour pivoter "
     "à gauche ou à droite.",
     "Déplacez la [SOURIS] pour monter, descendre et pivoter à gauche ou à droite."},
    {"Faites tourner le stick analogique gauche pour faire pivoter le canon",
     "Maintenez [MOVE_LEFT] ou [MOVE_RIGHT] pour faire pivoter le canon"},
    {"Faites tourner le stick analogique droit pour abaisser ou remonter le canon",
     "Décrivez des cercles avec la [SOURIS] pour abaisser ou remonter le canon"},
    {"Faites tourner le stick analogique droit dans le sens", "Décrivez des cercles avec la [SOURIS] dans le sens"},
    {"Stick analogique droit - ", "[SOURIS] - "},
    {"Orientez le stick analogique droit vers", "Déplacez la [SOURIS] vers"},
    {"Appuyez sur le stick analogique droit pour changer", "Appuyez sur ~r3 pour changer"},
    {"Appuyez longuement sur la touche SELECT", "Appuyez longuement sur [SELECT]"},
    {"Orientez les deux sticks analogiques", "[USE_BOTH_STICKS]"},
    {"Orientez les sticks analogiques", "[USE_BOTH_STICKS]"},
    {"Orientez le stick analogique gauche", "[USE_LEFT_STICK]"},
    {"Orientez le stick analogique droit", "[USE_RIGHT_STICK]"},
};
constexpr Phrase kSpanishSticks[] = {
    {"Usa los sticks izquierdo y derecho para moverte y mirar.", "[USE_BOTH_STICKS] para moverte y mirar."},
    {"Gira el stick derecho \nen medio círculo para remar.", "Mueve el [RATÓN] \nen medio círculo para remar."},
    {"Gira el stick derecho para girar arriba y abajo. \nGira el stick izquierdo para girar a izquierda y",
     "Mueve el [RATÓN] para girar arriba, abajo, a izquierda y"},
    {"Gira el stick izquierdo para mover el cañón", "Usa [MOVE_LEFT] o [MOVE_RIGHT] para mover el cañón"},
    {"Gira el stick derecho para subir o bajar el cañón", "Mueve el [RATÓN] en círculos para subir o bajar el cañón"},
    {"Gira el stick derecho en sentido", "Mueve el [RATÓN] en sentido"},
    {"Mueve el stick derecho hacia arriba y hacia abajo", "Mueve el [RATÓN] hacia arriba y hacia abajo"},
    {"Mueve el stick derecho a", "Mueve el [RATÓN] a"},
    {"Haz clic en el stick derecho para cambiar", "Pulsa ~r3 para cambiar"},
    {"Mantén pulsado SELECT", "Mantén pulsado [SELECT]"},
    {"Mueve ambos sticks", "[USE_BOTH_STICKS]"},
    {"Mueve el stick izquierdo", "[USE_LEFT_STICK]"},
    {"Mueve el stick derecho", "[USE_RIGHT_STICK]"},
};
constexpr Phrase kItalianSticks[] = {
    {"Usa la levetta sinistra e la levetta destra per muoverti e guardarti attorno",
     "[USE_BOTH_STICKS] per muoverti e guardarti attorno"},
    {"esegui un mezzo cerchio \ncon la levetta destra", "esegui un mezzo cerchio \ncon il [MOUSE]"},
    {"Ruota la levetta destra per alzare e abbassare - Ruota la levetta sinistra per girare a destra e a sinistra",
     "Muovi il [MOUSE] per alzare, abbassare e girare a destra e a sinistra"},
    {"Ruota la levetta sinistra per spostare il mortaio", "Usa [MOVE_LEFT] o [MOVE_RIGHT] per spostare il mortaio"},
    {"Ruota la levetta destra per alzare e abbassare il mortaio",
     "Muovi il [MOUSE] in cerchio per alzare e abbassare il mortaio"},
    {"Ruota la levetta destra in senso", "Ruota il [MOUSE] in senso"},
    {"Muovi la levetta destra su e giù", "Muovi il [MOUSE] su e giù"},
    {"Muovi la levetta destra a sinistra", "Muovi il [MOUSE] a sinistra"},
    {"Premi la levetta destra per cambiare", "Premi ~r3 per cambiare"},
    {"Tieni premuto il tasto SELECT", "Tieni premuto [SELECT]"},
    {"Usa entrambe le levette", "[USE_BOTH_STICKS]"},
    {"Muovi entrambe le levette", "[USE_BOTH_STICKS]"},
    {"Muovi la levetta sinistra", "[USE_LEFT_STICK]"},
    {"Muovi la levetta destra", "[USE_RIGHT_STICK]"},
};
constexpr std::span<const Phrase> kSticksByLanguage[] = {kEnglishSticks, kFrenchSticks, kSpanishSticks,
                                                         kItalianSticks};

// the words the keyboard's prompts add around keys, as each language's own prompts word them
struct Words {
    const char* press;
    const char* hold;
    const char* use;  // USE before its key, as Call of Duty 2 names it
    const char* either;
    const char* unbound;
    const char* use_keys;  // the move keys, as a sentence's start
    const char* and_mouse;
    const char* use_mouse;
};
constexpr Words kWords[] = {
    {"Press ", "Hold ", "USE ", " or ", "[Unbound]", "Use ", " and the [MOUSE]", "Use the [MOUSE]"},
    {"Appuyez sur ", "Appuyez longuement sur ", "UTILISER ", " ou ", "[Non assigné]", "Utilisez ", " et la [SOURIS]",
     "Utilisez la [SOURIS]"},
    {"Pulsa ", "Mantén pulsado ", "USAR ", " o ", "[Sin asignar]", "Usa ", " y el [RATÓN]", "Usa el [RATÓN]"},
    {"Premi ", "Tieni premuto ", "USA ", " o ", "[Non assegnato]", "Usa ", " e il [MOUSE]", "Usa il [MOUSE]"},
};

// a language's own press and hold before a command in brackets, as the English ones are read by KeyPrompts
constexpr Phrase kFrenchLeads[] = {
    {"Appuyez longuement sur [", "[HOLD_"},
    {"Appuyez sur [USE]", "[PRESS_USE]"},
    {"Appuyez sur [ACTIVATE]", "[PRESS_ACTIVATE]"},
};
constexpr Phrase kSpanishLeads[] = {
    {"Mantén pulsado [", "[HOLD_"},
    {"Presiona y mantén [", "[HOLD_"},
    {"Pulsa [USE]", "[PRESS_USE]"},
    {"Pulsa [ACTIVATE]", "[PRESS_ACTIVATE]"},
};
constexpr Phrase kItalianLeads[] = {
    {"Tieni premuto [", "[HOLD_"},
    {"Premere senza rilasciare [", "[HOLD_"},
    {"Premi [USE]", "[PRESS_USE]"},
    {"Premi [ACTIVATE]", "[PRESS_ACTIVATE]"},
};
constexpr std::span<const Phrase> kLeadsByLanguage[] = {{}, kFrenchLeads, kSpanishLeads, kItalianLeads};

using TextPair = std::pair<std::string, std::string>;

std::vector<TextPair> Latin1Phrases(std::span<const Phrase> phrases) {
    std::vector<TextPair> out;
    for (const Phrase& p : phrases) out.emplace_back(Latin1(p.from), Latin1(p.to));
    return out;
}

// the game's language's words, in its texts' Latin-1
struct TextWords {
    std::string press, hold, use, either, unbound, use_keys, and_mouse, use_mouse;
    std::vector<TextPair> sticks, leads;
};

const TextWords& LanguageWords() {
    static const TextWords words = [] {
        const Words& w = ForLanguage(kWords);
        return TextWords{Latin1(w.press),     Latin1(w.hold),      Latin1(w.use),
                         Latin1(w.either),    Latin1(w.unbound),   Latin1(w.use_keys),
                         Latin1(w.and_mouse), Latin1(w.use_mouse), Latin1Phrases(ForLanguage(kSticksByLanguage)),
                         Latin1Phrases(ForLanguage(kLeadsByLanguage))};
    }();
    return words;
}

// what a controller picture is on the keyboard
struct Icon {
    const char* name;
    const char* menu;        // keys that work the menus (key_pad.cpp), null where only battle has one
    keys::Action battle[3];  // actions that press the button there; the first with a key is shown, the last repeats
};
constexpr Icon kIcons[] = {
    {"cross", "[Enter]", {keys::kStandJump, keys::kJumpStanceUp, keys::kJumpStanceUp}},
    {"circle", "[Escape]", {keys::kGoToCrouch, keys::kToggleCrouch, keys::kCrouch}},
    {"square", "[Del]", {keys::kUse, keys::kReload, keys::kReload}},
    {"triangle", "[Tab]", {keys::kSwitchWeapon, keys::kSwitchWeapon, keys::kSwitchWeapon}},
    {"r1", nullptr, {keys::kAttack, keys::kAttack, keys::kAttack}},
    {"l1", nullptr, {keys::kToggleAim, keys::kAim, keys::kAim}},
    {"r2", nullptr, {keys::kFrag, keys::kFrag, keys::kFrag}},
    {"l2", nullptr, {keys::kSmoke, keys::kSmoke, keys::kSmoke}},
    {"r3", nullptr, {keys::kMeleeBreath, keys::kMelee, keys::kMelee}},
    {"l3", nullptr, {keys::kBinoculars, keys::kBinoculars, keys::kBinoculars}},
    {"forward", "[Up Arrow]", {keys::kForward, keys::kForward, keys::kForward}},
    {"back", "[Down Arrow]", {keys::kBackpedal, keys::kBackpedal, keys::kBackpedal}},
    {"left", "[Left Arrow]", {keys::kMoveLeft, keys::kMoveLeft, keys::kMoveLeft}},
    {"right", "[Right Arrow]", {keys::kMoveRight, keys::kMoveRight, keys::kMoveRight}},
    {"select", nullptr, {keys::kScores, keys::kScores, keys::kScores}},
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
    std::string first = GameWords(keys::KeyLabel(keys::Key(action, 0)));
    std::string second = GameWords(keys::KeyLabel(keys::Key(action, 1)));
    if (first.empty()) first.swap(second);
    if (first.empty()) return LanguageWords().unbound;
    return second.empty() ? "[" + first + "]" : "[" + first + LanguageWords().either + second + "]";
}

std::string Keys(const keys::Action (&actions)[3]) {
    for (keys::Action action : actions)
        if (Bound(action)) return Keys(action);
    return Keys(actions[0]);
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
    const TextWords& words = LanguageWords();
    if (name == "USE_LEFT_STICK") return words.use_keys + MoveKeys();
    if (name == "USE_RIGHT_STICK") return words.use_mouse;
    if (name == "USE_BOTH_STICKS") return words.use_keys + MoveKeys() + words.and_mouse;
    bool prone = name == "HOLD_STANCE_DOWN";
    bool hold = !prone && TakePrefix(name, "HOLD_");
    bool verb = TakePrefix(name, "PRESS_") || TakePrefix(name, "VERB_") || hold || prone;
    for (const Command& c : kCommands) {
        if (name != c.name) continue;
        // aim is a hold only without a toggle
        bool aim_held = c.actions[0] == keys::kToggleAim && !Bound(keys::kToggleAim);
        std::string out;
        if (verb) out = (hold && c.held) || aim_held ? words.hold : words.press;
        if (verb && c.actions[0] == keys::kUse) out += words.use;
        return out + Keys(c.actions);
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
    Replace(text, "_NOLEGACY]", "]");
    for (const auto& [from, to] : LanguageWords().leads) Replace(text, from, to);
    if (GameLanguage() == Language::English) {
        for (const Phrase& p : kPhrases) Replace(text, p.from, p.to);
        Replace(text, "to aim down the weapon sights.", AimPhrase());
        text = std::regex_replace(text, kHoldWords, "[HOLD_$1]");
        text = std::regex_replace(text, kUseWords, "[PRESS_$1]");
        text = std::regex_replace(text, kSwap, "[HOLD_USE] to swap for ");
        text = std::regex_replace(text, kPickUp, "[HOLD_USE] to pick up ");
    }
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

std::string KeyIcons(std::string text, bool battle, bool both_triggers) {
    Replace(text, "Pull ~", "Press ~");
    std::string out;
    size_t at = 0;
    for (size_t tilde; (tilde = text.find('~', at)) != std::string::npos;) {
        size_t end = text.find_first_not_of("abcdefghijklmnopqrstuvwxyz_0123456789", tilde + 1);
        if (end == std::string::npos) end = text.size();
        std::string_view name = std::string_view(text).substr(tilde + 1, end - tilde - 1);
        std::string key = text.substr(tilde, end - tilde);
        if (both_triggers && name == "l1") name = "r1";
        else if (both_triggers && name == "r1") name = "l1";
        for (const Icon& i : kIcons)
            if (name == i.name) key = battle || !i.menu ? Keys(i.battle) : GameWords(i.menu);
        for (const Phrase& i : kMenuIcons)
            if (name == i.from) key = GameWords(i.to);
        out += text.substr(at, tilde - at) + key;
        at = end;
    }
    return out + text.substr(at);
}

std::string KeyTutorial(std::string text, bool battle, bool both_triggers) {
    bool named = false;
    for (const auto& [from, to] : LanguageWords().sticks) {
        if (text.find(from) == std::string::npos) continue;
        Replace(text, from, to);
        named = true;
    }
    return named ? KeyIcons(KeyPrompts(text), battle, both_triggers) : "";
}

bool IsButtonRow(const char* text) { return text[0] == '~' && std::strchr(text, ' '); }

}  // namespace cod3
