// the game's prompts for the keyboard: the binds in brackets and Call of Duty 2's wording
#pragma once
#include <string>

namespace cod3 {

// the commands a text names, [HOLD_USE] to Press USE [F]
std::string KeyPrompts(std::string text);

// the controller pictures in a text, ~cross to [Enter]; in a battle action to the key that works it
std::string KeyIcons(std::string text, bool battle);

}  // namespace cod3
