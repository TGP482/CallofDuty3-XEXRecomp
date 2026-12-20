// Text the recomp adds to the game's menus and the F10 panel, in the language the game booted with
#pragma once
#include <string>
#include <string_view>

namespace cod3 {

// each phrase with an entry, the longest from each word start, translated; the rest kept, and all of it in English.
// Phrases match in any case and come out in capitals where the English was. UTF-8 in and out
std::string Translate(std::string_view english);

// the same in the game's texts' Latin-1
std::string GameWords(std::string_view english);

}  // namespace cod3
