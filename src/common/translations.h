// Text the recomp adds to the game's menus and the F10 panel, in the language the game booted with
#pragma once
#include <string>
#include <string_view>

namespace cod3 {

// with the phrases that have a translation in it, in the game's texts' Latin-1
std::string GameWords(std::string_view english);

void AddPhrases();  // to those the F10 panel has

}  // namespace cod3
