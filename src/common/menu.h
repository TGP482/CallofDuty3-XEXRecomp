// the options panel on F10
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace cod3 {

bool MenuOpen();
void ToggleMenu();

// GameInfo hooks
void DrawUi(double fps);
bool MenuMessage(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result);

// the RECOMP SETTINGS page as the game's own options menu shows it (game/options_menu.cpp), any thread
namespace options {

struct Row {
    bool heading;
    int id;
    const char* label;
};
std::vector<Row> Rows();
std::string Value(const Row& row);
void Step(const Row& row, int step);  // applied and saved, but held for the monitor, display mode and resolution
bool Held();
void Apply();  // the held ones
void DropHeld();
void Reset();

}  // namespace options

}  // namespace cod3
