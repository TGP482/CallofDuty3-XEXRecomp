// a question in the game's own dialog box
#pragma once
#include <cstdint>

struct PPCContext;

namespace cod3 {

// Yes or No with No selected, as the game asks before it leaves a level. yes is a guest function that returns 1 to
// close the box
void AskYesNo(PPCContext& ctx, uint32_t message, uint32_t yes);

}  // namespace cod3
