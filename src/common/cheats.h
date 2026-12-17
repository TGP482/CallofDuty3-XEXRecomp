// the F10 panel's debug page: levels to load, invincibility and infinite ammo
#pragma once

namespace cod3 {

// in the order the game numbers them, under its own English names
inline constexpr const char* kLevels[] = {
    "SAINT LO",        "THE ISLAND", "NIGHT DROP",   "MAYENNE BRIDGE", "FALAISE ROAD", "FUEL PLANT",
    "THE BLACK BARON", "THE FOREST", "LAISON RIVER", "THE CROSSROADS", "HOSTAGE",      "THE CORRIDOR OF DEATH",
    "THE MACE",        "CHAMBOIS",
};

bool CanLoadLevel();  // not before the title screen is left, which loads the player's progress; any thread
void LoadLevel(int level);  // an index into kLevels, taken up on the game's next frame; any thread

}  // namespace cod3
