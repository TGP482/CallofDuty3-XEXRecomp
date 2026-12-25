// the recomp's settings in the game's own options menu, guest thread
#pragma once
#include <cstdint>

struct PPCContext;

namespace cod3 {

// by options::Page
inline constexpr const char* kPageNames[] = {"RECOMP SETTINGS", "MOUSE AND KEYBOARD", "EXTENDED CONTROLS"};
inline constexpr const char* kPageNotes[] = {"Configure display, graphics and other PC options.",
                                             "Configure mouse options and key bindings.",
                                             "Configure vibration and gyro aiming."};

void OpenRecompPage(PPCContext& ctx, uint32_t pause_menu, int page);  // by options::Page
uint32_t RecompValues(uint32_t page);  // its menu of value texts while the page shows the recomp's, else 0
uint32_t RecompArrow(uint32_t page, int line, int side);  // beside the recomp's value on that line, 0 for none
bool ValueOpens(uint32_t page, int line);  // a click on the line's value is A, not left or right

// nglListAddString about to draw: an achievement row's label gets its picture in front and moves right of it
void AddAchievementRowIcon(PPCContext& ctx);

}  // namespace cod3
