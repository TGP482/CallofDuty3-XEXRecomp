// Call of Duty 2's console on the tilde key. The game kept its commands and dvars but lost the console and its prints.
#pragma once
#include <string>
#include <vector>

namespace cod3::console {

bool Open();
void Draw();  // DrawUi's, render thread

// guest thread
void Print(const std::string& text);
std::vector<std::string> TakeCommands();  // the lines entered since the last call
bool WantsNames();  // Tab needs the game's command and dvar names
void SetNames(std::vector<std::string> names);

}  // namespace cod3::console
