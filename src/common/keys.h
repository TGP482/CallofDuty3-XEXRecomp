// keyboard and mouse binds: Call of Duty 2's actions, default keys and wording, two keys an action; a bind names the US
// layout key at a position, so it stays where it is on any layout
#pragma once
#include <cstdint>
#include <string>

#include "common/image.h"

namespace cod3::keys {

// in the order of Call of Duty 2's options menu: Look, Move, Shoot, Interact
enum Action : int {
    kLookUp, kLookDown, kMouseLook, kCenterView,
    kForward, kBackpedal, kMoveLeft, kMoveRight, kLeanLeft, kLeanRight, kStandJump, kGoToCrouch, kGoToProne,
    kJumpStanceUp, kStanceDown, kStanceUp, kToggleCrouch, kToggleProne, kCrouch, kProne, kTurnLeft, kTurnRight, kStrafe,
    kSprint, kAttack, kToggleAim, kAim, kSwitchWeapon, kReload, kFrag, kSmoke, kBinoculars, kMeleeBreath, kMelee,
    kHoldBreath, kScores, kUse, kConsole, kScreenshot, kTalk,
    kActionCount
};
constexpr int kFirstMove = kForward;
constexpr int kFirstShoot = kAttack;
constexpr int kFirstInteract = kScores;
constexpr int kListed = kMultiplayer ? kActionCount : kTalk;  // the options menu's
constexpr int kSlots = 2;

// the wheel's notches as keys, on virtual key codes Windows leaves unassigned
constexpr uint8_t kWheelUp = 0x0E;
constexpr uint8_t kWheelDown = 0x0F;

const char* Label(int action);
uint8_t Key(int action, int slot);  // 0 for none
void Bind(int action, uint8_t vk, int slot);  // takes the key from any other action, 0 clears
void ResetBinds();
std::string KeyLabel(uint8_t vk);  // as the player's layout prints it, "" for none
uint8_t PressedKey();  // a bindable key or mouse button held now, 0 for none
bool Pressed(uint8_t vk);  // held now, whoever has the keyboard; the wheel never is

// the game has the keyboard: its window is in front, the panel closed and player 1 set to use it
bool Listening();
bool Down(uint8_t vk);  // held while Listening; the wheel never is
bool Held(int action);  // either of its keys
void Spend(uint8_t vk);  // a key held now counts as up until it is let go
void SpendAll();
void TakeKeys(bool on);  // a menu waits for a key to bind, so nothing else hears them
bool Taken();

// the keyboard or mouse was used after the controller; any thread
bool KbmActive();
void NoteKbm(bool active);

void Load(const void* table);
void Save(void* table);

}  // namespace cod3::keys
