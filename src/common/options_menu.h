// the recomp's settings in the game's own options menu, guest thread
#pragma once
#include <cstdint>

struct PPCContext;

namespace cod3 {

void OpenRecompPage(PPCContext& ctx, uint32_t pause_menu, int page);  // by options::Page
uint32_t RecompValues(uint32_t page);  // its menu of value texts while the page shows the recomp's, else 0
bool ValueOpens(uint32_t page, int line);  // a click on the line's value is A, not left or right

}  // namespace cod3
