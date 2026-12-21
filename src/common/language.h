// the language the game runs in, and its texts' Latin-1 written here as UTF-8
#pragma once
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace cod3 {

// the languages the releases ship, in the order the per language tables keep
enum class Language { English, French, Spanish, Italian, Count };

Language GameLanguage();  // the console's language this run

// one per language, picked by the game's
template <class T>
const T& ForLanguage(const T (&by)[size_t(Language::Count)]) {
    return by[size_t(GameLanguage())];
}

std::string Latin1(std::string_view utf8);

// one of the texts' letters as a capital, à to þ too
char Capital(char c);

// a wording and what replaces it
struct Phrase {
    const char* from;
    const char* to;
};
struct Latin1Phrase {
    std::string from;
    std::string to;
};
std::vector<Latin1Phrase> Latin1Phrases(std::span<const Phrase> phrases);

// as Latin-1 counts it: UTF-8 continuation bytes are part of the letter before
constexpr size_t Latin1Length(std::string_view utf8) {
    size_t n = 0;
    for (char c : utf8) n += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    return n;
}

}  // namespace cod3
