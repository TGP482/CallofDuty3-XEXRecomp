// The game's texts without the console's names. Each phrase is no longer than the one it replaces, so the game's own
// copy is changed in place as it looks a text up.
#include <cstring>
#include <string>

#include "xdk/hle.h"

PPC_EXTERN_FUNC(GUEST_ORIG(Game_TextRecord));

namespace {

struct Phrase {
    const char* from;
    const char* to;
};
// longer ones first
constexpr Phrase kPhrases[] = {
    {"Please don't turn off your console.", "Please don't close the game."},
    {"Xbox 360 Controller", "controller"},
    {"Gamer Profile", "profile"},
    {"SIGNED IN: ", "PROFILE: "},
    {"XBOX LIVE", "ONLINE"},
    {"Xbox Live", "Online"},
    {"Xbox 360", "PC"},
    {"Xbox", "PC"},
};

constexpr bool Fits() {
    for (const Phrase& p : kPhrases)
        if (std::char_traits<char>::length(p.to) > std::char_traits<char>::length(p.from)) return false;
    return true;
}
static_assert(Fits());

constexpr uint32_t kText = 0x08;  // in a text's record

void Reword(char* text) {
    for (const Phrase& p : kPhrases) {
        size_t from = std::strlen(p.from);
        size_t to = std::strlen(p.to);
        for (char* at = text; (at = std::strstr(at, p.from)); at += to) {
            std::memcpy(at, p.to, to);
            std::memmove(at + to, at + from, std::strlen(at + from) + 1);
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
