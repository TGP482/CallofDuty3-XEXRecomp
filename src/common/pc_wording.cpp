// The game's texts without the console's names, in each language a release ships. Each phrase is no longer than the one
// it replaces, so the game's own copy is changed in place as it looks a text up.
#include <cstring>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "common/language.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(GUEST_ORIG(Game_TextRecord));

namespace {

struct Phrase {
    const char* from;
    const char* to;
};
using Phrases = std::span<const Phrase>;

// each language's own, longer ones first
constexpr Phrase kEnglish[] = {
    {"Please do not turn off your Xbox console.", "Please do not close the game."},
    {"Please don't turn off your Xbox console.", "Please don't close the game."},
    {"Please don't turn off your console.", "Please don't close the game."},
    {"the Xbox 360 Dashboard", "the desktop"},
    {"the Xbox Dashboard", "the desktop"},
    {"Xbox 360 Console", "PC"},
    {"another console", "another PC"},
    {"Xbox Communicator", "headset"},
    {"Xbox 360 Controller", "controller"},
    {"Xbox Controller", "controller"},
    {"Gamer Profile", "profile"},
    {"SIGNED IN: ", "PROFILE: "},
    {"XBOX LIVE", "ONLINE"},
    {"Xbox Live", "Online"},
};
constexpr Phrase kFrench[] = {
    {"Ne pas éteindre la console lorsque l'indicateur d'accès disque dur clignote.",
     "Ne pas fermer le jeu pendant la sauvegarde."},
    {"Ne pas éteindre la console Xbox 360.", "Ne pas fermer le jeu."},
    {"Ne pas éteindre la console Xbox.", "Ne pas fermer le jeu."},
    {"Vous allez revenir à l'Interface Xbox.", "Vous allez quitter le jeu."},
    {"Revenir à l'Interface Xbox", "Quitter vers le bureau"},
    {"Ouvrir l'Interface Xbox ?", "Quitter le jeu ?"},
    {" depuis l'Interface Xbox", ""},
    {"une autre console", "un autre PC"},
    {"console Xbox 360", "PC"},
    {"la manette Xbox 360", "la manette"},
    {"la manette Xbox", "la manette"},
    {"COMMUNICATOR XBOX", "CASQUE"},
    {"communicator Xbox", "casque"},
    {"La Xbox", "Le PC"},
    {"sur Xbox Live", "en ligne"},
    {"de Xbox Live", "en ligne"},
    {"XBOX LIVE", "EN LIGNE"},
    {"Xbox Live", "en ligne"},
};
constexpr Phrase kSpanish[] = {
    {"No apagar la consola Xbox.", "No cerrar el juego."},
    {"No apagar la consola.", "No cerrar el juego."},
    {"a la Interfaz Xbox 360", "al escritorio"},
    {"al interfaz de Xbox", "al escritorio"},
    {"en otra consola", "en otro PC"},
    {"consola Xbox 360", "PC"},
    {"mando de Xbox 360", "mando"},
    {"el Xbox Communicator", "los auriculares"},
    {"Xbox Communicator", "auriculares"},
    {"de Xbox Live", "en línea"},
    {"en Xbox Live", "en línea"},
    {"XBOX LIVE", "EN LÍNEA"},
    {"Xbox Live", "en línea"},
};
constexpr Phrase kItalian[] = {
    {"Non spegnere la console quando la spia accesso disco fisso lampeggia.",
     "Non chiudere il gioco durante il salvataggio."},
    {"Non spegnere la console.", "Non chiudere il gioco."},
    {"Non spegnere Xbox.", "Attendere."},
    {"alla Xbox 360 Dashboard", "al desktop"},
    {"alla Dashboard", "al desktop"},
    {"all'interfaccia Xbox", "al desktop"},
    {"una sola \nconsole Xbox 360", "un solo PC"},
    {"su un'altra console", "su un altro PC"},
    {"Xbox non dispone di", "Il PC non ha"},
    {"il controller Xbox 360", "il controller"},
    {"il controller Xbox", "il controller"},
    {"l'Xbox Communicator", "le cuffie"},
    {"Xbox Communicator", "cuffie"},
    {"da Xbox Live Marketplace", "dal Marketplace"},
    {"a Xbox Live Marketplace", "al Marketplace"},
    {"disconnettiti da Xbox Live", "disconnettiti online"},
    {"su Xbox Live", "online"},
    {"di Xbox Live", "online"},
    {"XBOX LIVE", "ONLINE"},
    {"Xbox Live", "online"},
};
constexpr Phrases kByLanguage[] = {kEnglish, kFrench, kSpanish, kItalian};
// every language's, after its own
constexpr Phrase kShared[] = {
    {"Xbox 360", "PC"},
    {"Xbox", "PC"},
};

// the game's copy is changed in place, so no phrase may grow
constexpr bool Fits(Phrases phrases) {
    for (const Phrase& p : phrases)
        if (cod3::Latin1Length(p.to) > cod3::Latin1Length(p.from)) return false;
    return true;
}
static_assert(Fits(kEnglish) && Fits(kFrench) && Fits(kSpanish) && Fits(kItalian) && Fits(kShared));

using TextPair = std::pair<std::string, std::string>;

std::vector<TextPair> Latin1Phrases() {
    std::vector<TextPair> out;
    for (Phrases list : {cod3::ForLanguage(kByLanguage), Phrases(kShared)})
        for (const Phrase& p : list) out.emplace_back(cod3::Latin1(p.from), cod3::Latin1(p.to));
    return out;
}

constexpr uint32_t kText = 0x08;  // in a text's record

void Reword(char* text) {
    static const std::vector<TextPair> phrases = Latin1Phrases();
    for (const auto& [from, to] : phrases) {
        for (char* at = text; (at = std::strstr(at, from.c_str())); at += to.size()) {
            std::memcpy(at, to.data(), to.size());
            std::memmove(at + to.size(), at + from.size(), std::strlen(at + from.size()) + 1);
        }
    }
}

}  // namespace

// (texts, name's hash): a text's record, 0 for none
PPC_FUNC(GUEST(Game_TextRecord)) {
    GUEST_ORIG(Game_TextRecord)(ctx, base);
    uint32_t record = uint32_t(ctx.r[3]);
    uint32_t text = record ? kernel::R32(record + kText) : 0;
    if (text) Reword(reinterpret_cast<char*>(kernel::HostPtr(text)));
}
