// what the game is doing, read from its memory; guest threads only
#pragma once
#include <cstdint>

namespace cod3 {

uint32_t Client();  // player 1's client struct
uint32_t ClientIndex();
int ClientPort();  // the controller port the client reads
// in split screen the keyboard and mouse drive only the client on their port; single player has one client
bool KeyboardClient();
uint32_t Player();  // player 1's entity, only in a level

// the client's part of a split screen, 0 for all of it; single player has no other
inline constexpr int kTopHalf = 3;
inline constexpr int kBottomHalf = 4;
inline constexpr int kQuarters = 5;  // to 8: top left, top right, bottom left, bottom right
int SplitView();
double ViewLeft();  // on the 640 wide screen
double ViewWidth();

bool InLevel();  // paused or not
// a level runs with no menu or cutscene over it
bool Playing();
bool Paused();
bool InCinematic();  // a movie plays
bool MoviePlaying();  // an intro, a level's opening movie or any other FMV; any thread
bool AtTitle();  // the press start screen
bool PastTitle();  // in the main menu or a level
bool InCutscene();  // a scene in the level shows through its own camera

// a scripted struggle, rowing or mortar, which reads the controller itself
bool InBattleAction();
bool ReturningGrenade();  // the one that looks and moves as in play
bool Rowing();  // each stroke is a turn of the stick
bool InStroke();  // the oars are being pulled
bool AtMortar();  // its barrel is turned by spinning the sticks
bool SwingingStick();  // the stick goes up and down or left and right, a lever moves as fast as it swings
// the picture of the button it waits for, "~cross", "" for none; texts name it by the token
const char* BattleButton();
// it waits for the left and right triggers in turn, their pictures on their own sides
bool BothTriggers();
inline constexpr const char* kBattleToken = "[BATTLE_ACTION_BUTTON]";
// the game bound attack to the left trigger, as its swapped controller layouts do
bool AttackOnLeft();
bool BinocularsUp();

bool Driving();  // a vehicle read its steering in the last 250 ms
void NoteDriving();

}  // namespace cod3
