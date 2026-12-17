#include "common/mouse.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>

#include "app/app.h"
#include "common/keys.h"
#include "common/menu.h"

namespace cod3 {

namespace {

constexpr UINT_PTR kCursorTimer = 0x434F4433;  // no other timer on the window
constexpr UINT kCursorPollMs = 16;
constexpr uint64_t kPlayTimeoutMs = 250;

std::atomic<uint64_t> g_play_ms{0};
std::atomic<int> g_dx{0};
std::atomic<int> g_dy{0};
std::atomic<int> g_wheel{0};  // in WHEEL_DELTA units
bool g_captured = false;  // window thread

HWND Hwnd() { return static_cast<HWND>(app::Window()); }

// the cursor held on the window's middle pixel, hidden by WM_SETCURSOR
void Capture() {
    if (g_captured) return;
    g_captured = true;
    RECT r;
    GetClientRect(Hwnd(), &r);
    POINT centre{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
    ClientToScreen(Hwnd(), &centre);
    RECT hold{centre.x, centre.y, centre.x + 1, centre.y + 1};
    ClipCursor(&hold);
    SetCursor(nullptr);
}

void Release() {
    if (!g_captured) return;
    g_captured = false;
    ClipCursor(nullptr);
    g_dx = 0;
    g_dy = 0;
}

void UpdateCapture() {
    if (GetTickCount64() - g_play_ms < kPlayTimeoutMs && keys::Listening()) Capture();
    else Release();
}

void RawMouse(intptr_t lp) {
    RAWINPUT raw;
    UINT size = sizeof(raw);
    if (GetRawInputData(HRAWINPUT(lp), RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) == UINT(-1)) return;
    const RAWMOUSE& mouse = raw.data.mouse;
    if (raw.header.dwType != RIM_TYPEMOUSE || (mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) return;
    if (!mouse.lLastX && !mouse.lLastY) return;
    keys::NoteKbm(true);
    if (!g_captured) return;
    g_dx += mouse.lLastX;
    g_dy += mouse.lLastY;
}

}  // namespace

Motion TakeMotion() { return {float(g_dx.exchange(0)), float(g_dy.exchange(0))}; }

int TakeWheel() {
    int notches = g_wheel / WHEEL_DELTA;
    g_wheel -= notches * WHEEL_DELTA;
    return notches;
}

void NotePlay() { g_play_ms = GetTickCount64(); }

void MouseWindow(void* hwnd) {
    RAWINPUTDEVICE mouse{0x01, 0x02, 0, static_cast<HWND>(hwnd)};  // generic desktop, mouse
    RegisterRawInputDevices(&mouse, 1, sizeof(mouse));
    SetTimer(static_cast<HWND>(hwnd), kCursorTimer, kCursorPollMs, nullptr);
}

bool MouseMessage(void*, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
    switch (msg) {
        case WM_INPUT:
            RawMouse(lp);
            return false;
        case WM_MOUSEWHEEL:
            g_wheel += GET_WHEEL_DELTA_WPARAM(wp);
            return false;
        case WM_TIMER:
            if (wp != kCursorTimer) return false;
            UpdateCapture();
            *result = 0;
            return true;
        case WM_KILLFOCUS:
            Release();
            return false;
        case WM_SETCURSOR:
            if (LOWORD(lp) != HTCLIENT || !g_captured) return false;
            SetCursor(nullptr);
            *result = TRUE;
            return true;
    }
    return false;
}

}  // namespace cod3
