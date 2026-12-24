// raw mouse motion and the wheel, the cursor held in the window while a level is played
#pragma once
#include <cstdint>
#include <optional>

namespace cod3 {

struct Motion {  // counts, right and down positive
    float x = 0;
    float y = 0;
};
Motion TakeMotion();  // since the last take
Motion Smoothed(Motion now);  // averaged with the last one by SMOOTH MOUSE (mouse_look.cpp)
inline constexpr float kDegreesPerCount = 0.022f;  // m_yaw and m_pitch
int TakeWheel();  // notches since the last take, up positive; any thread
void NotePlay();  // guest thread, each frame the mouse belongs to the game
bool MouseMoved();  // the view turned by it this frame, guest thread (mouse_look.cpp)

// on the game's 640x480 screen
struct ScreenPoint {
    float x = 0;
    float y = 0;
};
std::optional<ScreenPoint> MenuPointer();  // the cursor while it is free over the game
bool TakeClick();  // a left click since the last take, not an old one

void* MenuCursor();  // window thread: cursor.png or cursor.dds beside the exe as a HCURSOR, null without one

// GameInfo hooks
void MouseWindow(void* hwnd);
bool MouseMessage(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result);

}  // namespace cod3
