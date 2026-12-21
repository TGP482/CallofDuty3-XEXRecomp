#include "common/language.h"

#include <cctype>
#include <cstdint>

#include "app/app.h"

cod3::Language cod3::GameLanguage() {
    switch (app::BootLanguage()) {
        case app::kFrench: return Language::French;
        case app::kSpanish: return Language::Spanish;
        case app::kItalian: return Language::Italian;
        default: return Language::English;
    }
}

// the letters the game's texts use are all two byte UTF-8, U+0080 to U+00FF
std::string cod3::Latin1(std::string_view utf8) {
    std::string out;
    for (size_t i = 0; i < utf8.size(); i++) {
        auto c = static_cast<unsigned char>(utf8[i]);
        if ((c & 0xE0) == 0xC0 && i + 1 < utf8.size()) {
            out += char(((c & 0x1F) << 6) | (static_cast<unsigned char>(utf8[++i]) & 0x3F));
            continue;
        }
        out += char(c);
    }
    return out;
}

char cod3::Capital(char c) {
    auto letter = static_cast<uint8_t>(c);
    bool accented = letter >= 0xE0 && letter != 0xF7 && letter != 0xFF;  // not the division sign or ÿ
    return accented ? char(letter - 0x20) : char(std::toupper(letter));
}

std::vector<cod3::Latin1Phrase> cod3::Latin1Phrases(std::span<const Phrase> phrases) {
    std::vector<Latin1Phrase> out;
    for (const Phrase& p : phrases) out.push_back({Latin1(p.from), Latin1(p.to)});
    return out;
}
