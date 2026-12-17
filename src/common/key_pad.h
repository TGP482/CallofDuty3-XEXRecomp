// the keyboard and mouse as a controller, for what the game reads from one alone: its menus, cutscenes, battle actions
// and the vehicles' cameras; in play the binds run the game's commands instead (game/commands.cpp)
#pragma once

namespace input {
struct Pad;
}

namespace cod3 {

// the held keys onto player 1's pad
void MergeKeys(input::Pad& pad);

// guest thread, whenever either side looks: keys held as a menu opens or closes do nothing there until let go
void UpdateKeyMode(bool playing);

}  // namespace cod3
