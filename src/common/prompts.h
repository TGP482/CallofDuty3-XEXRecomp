// the game's prompts for the keyboard: the binds in brackets and Call of Duty 2's wording
#pragma once
#include <string>

namespace cod3 {

// the commands a text names, [HOLD_USE] to Press USE [F]
std::string KeyPrompts(std::string text);

// the controller pictures in a text, ~cross to [Enter]; in a battle action to the key that works it;
// both_triggers: attack is the left one and aim the right one, as the mouse buttons are
std::string KeyIcons(std::string text, bool battle, bool both_triggers);

// a tutorial that names the controller's sticks, in the keyboard's and mouse's words; "" when it names none
std::string KeyTutorial(std::string text, bool battle, bool both_triggers);

// buttons given as the font's characters, by name
std::string NameButtons(std::string text);

// a menu's row of buttons, "~cross SELECT ~menu_back BACK"
bool IsButtonRow(const char* text);

}  // namespace cod3
