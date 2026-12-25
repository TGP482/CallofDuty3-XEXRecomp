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

// the RECOMP SETTINGS, MOUSE AND KEYBOARD and EXTENDED CONTROLS pages as the game's own options menu shows it
// (options_page.cpp), any thread
namespace options {

enum class Page : uint8_t { Settings, Controls, Extended };

struct Row {
    enum Kind : uint8_t { Heading, Value, Bind } kind;
    int id;  // a bind row's action
    const char* label;
};
std::vector<Row> Rows(Page page);
std::string Text(const Row& row);  // a value or a bind's keys
std::vector<std::string> Choices(const Row& row);  // each text a value row can step to, the setting is left as it is
// a value row only, applied and saved, but held for the monitor, display mode, resolution and renderer
void Step(const Row& row, int step);
// a value shown as a bar, in percent; below 0 for one shown as text
inline constexpr int kSliderStep = 5;
int Slider(const Row& row);
void Slide(const Row& row, int percent);
bool Held();
void Apply();  // the held ones
void DropHeld();
void Reset(Page page);

}  // namespace options

}  // namespace cod3
