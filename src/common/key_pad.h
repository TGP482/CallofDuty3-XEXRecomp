// the keyboard and mouse as a controller, for what the game reads from one alone: its menus, cutscenes, battle actions
// and the vehicles' cameras; in play the binds run the game's commands instead (commands.cpp)
#pragma once
#include <cstdint>

#include "common/mouse.h"

namespace input {
struct Pad;
}

namespace cod3 {

Motion MoveKeys();  // the held move keys, right and forward positive

// the held keys onto player 1's pad
void MergeKeys(input::Pad& pad);

// guest thread, whenever either side looks: keys held as a menu opens or closes do nothing there until let go
void UpdateKeyMode(bool playing);

// GameInfo hook: the motors the game set, scaled by VIBRATION STRENGTH, silent on keyboard and mouse
void Rumble(int port, uint16_t& left, uint16_t& right);

}  // namespace cod3
