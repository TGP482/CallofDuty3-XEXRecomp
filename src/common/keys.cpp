#include "common/keys.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <mutex>
#include <optional>

#include <toml++/toml.hpp>

#include "app/app.h"
#include "common/console.h"
#include "common/menu.h"
#include "core/input.h"

namespace cod3::keys {

namespace {

struct ActionInfo {
    const char* key;  // settings file name
    const char* label;
    uint8_t first;
    uint8_t second;
};

constexpr ActionInfo kActions[kActionCount] = {
    {"look_up", "Look Up", 0, 0},
    {"look_down", "Look Down", 0, 0},
    {"mouse_look", "Mouse Look", 0, 0},
    {"center_view", "Center View", 0, 0},
    {"forward", "Forward", 'W', 0},
    {"backpedal", "Backpedal", 'S', 0},
    {"move_left", "Move Left", 'A', 0},
    {"move_right", "Move Right", 'D', 0},
    {"lean_left", "Lean Left", 'Q', 0},
    {"lean_right", "Lean Right", 'E', 0},
    {"stand_jump", "Stand/Jump", VK_SPACE, 0},
    {"go_to_crouch", "Go to Crouch", 'C', 0},
    {"go_to_prone", "Go to Prone", VK_CONTROL, 0},
    {"jump_stance_up", "Jump/Stance Up", 0, 0},
    {"stance_down", "Stance Down", 0, 0},
    {"stance_up", "Stance Up", 0, 0},
    {"toggle_crouch", "Toggle Crouch", 0, 0},
    {"toggle_prone", "Toggle Prone", 0, 0},
    {"crouch", "Crouch", 0, 0},
    {"prone", "Prone", 0, 0},
    {"turn_left", "Turn Left", 0, 0},
    {"turn_right", "Turn Right", 0, 0},
    {"strafe", "Strafe", 0, 0},
    {"sprint", "Sprint", VK_MENU, 0},
    {"attack", "Attack", VK_LBUTTON, 0},
    {"toggle_aim", "Toggle Aim Down the Sight", VK_RBUTTON, 0},
    {"aim", "Aim Down the Sight", 0, 0},
    {"switch_weapon", "Switch Weapon", '1', '2'},
    {"reload", "Reload Weapon", 'R', 0},
    {"frag", "Throw Frag Grenade", VK_MBUTTON, 'G'},
    {"smoke", "Throw Smoke Grenade", '4', 0},
    {"binoculars", "Binoculars", 'B', 0},
    {"melee_breath", "Melee/Steady Sniper Rifle", VK_SHIFT, 0},
    {"melee", "Melee Attack", 0, 0},
    {"hold_breath", "Steady Sniper Rifle", 0, 0},
    {"scores", "Show Objectives/Scores", VK_TAB, 0},
    {"use", "Use", 'F', 0},
    {"console", "Console", VK_OEM_3, 0},
    {"screenshot", "Screenshot", VK_F12, 0},
};

struct Name {
    uint8_t vk;
    const char* name;
};

// Call of Duty 2's key names, which the settings file keeps; F3 dumps threads and F10 opens the panel, so they are no
// binds
constexpr Name kNames[] = {
    {VK_LBUTTON, "Left Mouse"}, {VK_RBUTTON, "Right Mouse"}, {VK_MBUTTON, "Middle Mouse"}, {VK_XBUTTON1, "Mouse 4"},
    {VK_XBUTTON2, "Mouse 5"}, {kWheelUp, "Wheel Up"}, {kWheelDown, "Wheel Down"},
    {VK_TAB, "Tab"}, {VK_RETURN, "Enter"}, {VK_ESCAPE, "Escape"}, {VK_SPACE, "Space"}, {VK_BACK, "Backspace"},
    {VK_UP, "Up Arrow"}, {VK_DOWN, "Down Arrow"}, {VK_LEFT, "Left Arrow"}, {VK_RIGHT, "Right Arrow"},
    {VK_MENU, "Alt"}, {VK_CONTROL, "Ctrl"}, {VK_SHIFT, "Shift"}, {VK_CAPITAL, "Caps Lock"},
    {VK_INSERT, "Ins"}, {VK_DELETE, "Del"}, {VK_NEXT, "Page Down"}, {VK_PRIOR, "Page Up"}, {VK_HOME, "Home"},
    {VK_END, "End"}, {VK_PAUSE, "Pause"}, {VK_NUMLOCK, "Num Lock"},
    {VK_F1, "F1"}, {VK_F2, "F2"}, {VK_F4, "F4"}, {VK_F5, "F5"}, {VK_F6, "F6"}, {VK_F7, "F7"}, {VK_F8, "F8"},
    {VK_F9, "F9"}, {VK_F11, "F11"}, {VK_F12, "F12"},
    {VK_NUMPAD7, "KP Home"}, {VK_NUMPAD8, "KP Up Arrow"}, {VK_NUMPAD9, "KP Page Up"}, {VK_NUMPAD4, "KP Left Arrow"},
    {VK_NUMPAD5, "KP 5"}, {VK_NUMPAD6, "KP Right Arrow"}, {VK_NUMPAD1, "KP End"}, {VK_NUMPAD2, "KP Down Arrow"},
    {VK_NUMPAD3, "KP Page Down"}, {VK_NUMPAD0, "KP Ins"}, {VK_DECIMAL, "KP Del"}, {VK_DIVIDE, "KP Slash"},
    {VK_SUBTRACT, "KP Minus"}, {VK_ADD, "KP Plus"}, {VK_MULTIPLY, "KP Star"},
    {'A', "A"}, {'B', "B"}, {'C', "C"}, {'D', "D"}, {'E', "E"}, {'F', "F"}, {'G', "G"}, {'H', "H"}, {'I', "I"},
    {'J', "J"}, {'K', "K"}, {'L', "L"}, {'M', "M"}, {'N', "N"}, {'O', "O"}, {'P', "P"}, {'Q', "Q"}, {'R', "R"},
    {'S', "S"}, {'T', "T"}, {'U', "U"}, {'V', "V"}, {'W', "W"}, {'X', "X"}, {'Y', "Y"}, {'Z', "Z"},
    {'0', "0"}, {'1', "1"}, {'2', "2"}, {'3', "3"}, {'4', "4"}, {'5', "5"}, {'6', "6"}, {'7', "7"}, {'8', "8"},
    {'9', "9"},
    {VK_OEM_3, "Backtick"}, {VK_OEM_MINUS, "Minus"}, {VK_OEM_PLUS, "Equals"}, {VK_OEM_4, "Left Bracket"},
    {VK_OEM_6, "Right Bracket"}, {VK_OEM_5, "Backslash"}, {VK_OEM_1, "Semicolon"}, {VK_OEM_7, "Quote"},
    {VK_OEM_COMMA, "Comma"}, {VK_OEM_PERIOD, "Period"}, {VK_OEM_2, "Slash"},
};

// the US layout's keys that other layouts print differently, by scan code
struct Position {
    uint8_t vk;
    uint8_t scan;
};
constexpr Position kPositions[] = {
    {'1', 0x02}, {'2', 0x03}, {'3', 0x04}, {'4', 0x05}, {'5', 0x06}, {'6', 0x07}, {'7', 0x08}, {'8', 0x09},
    {'9', 0x0A}, {'0', 0x0B}, {VK_OEM_MINUS, 0x0C}, {VK_OEM_PLUS, 0x0D},
    {'Q', 0x10}, {'W', 0x11}, {'E', 0x12}, {'R', 0x13}, {'T', 0x14}, {'Y', 0x15}, {'U', 0x16}, {'I', 0x17},
    {'O', 0x18}, {'P', 0x19}, {VK_OEM_4, 0x1A}, {VK_OEM_6, 0x1B},
    {'A', 0x1E}, {'S', 0x1F}, {'D', 0x20}, {'F', 0x21}, {'G', 0x22}, {'H', 0x23}, {'J', 0x24}, {'K', 0x25},
    {'L', 0x26}, {VK_OEM_1, 0x27}, {VK_OEM_7, 0x28}, {VK_OEM_3, 0x29}, {VK_OEM_5, 0x2B},
    {'Z', 0x2C}, {'X', 0x2D}, {'C', 0x2E}, {'V', 0x2F}, {'B', 0x30}, {'N', 0x31}, {'M', 0x32},
    {VK_OEM_COMMA, 0x33}, {VK_OEM_PERIOD, 0x34}, {VK_OEM_2, 0x35},
};

// the layout the player types with, per window thread
HKL Layout() { return GetKeyboardLayout(GetWindowThreadProcessId(static_cast<HWND>(app::Window()), nullptr)); }

// the key the player's layout has where the US layout has vk
UINT LiveKey(uint8_t vk) {
    for (const Position& p : kPositions) {
        if (p.vk != vk) continue;
        UINT live = MapVirtualKeyExW(p.scan, MAPVK_VSC_TO_VK_EX, Layout());
        return live ? live : vk;
    }
    return vk;
}

std::mutex g_bind_lock;
uint8_t g_binds[kActionCount][kSlots];
std::atomic<bool> g_spent[256];
std::atomic<bool> g_kbm{false};
std::atomic<bool> g_taken{false};

bool IsWheel(uint8_t vk) { return vk == kWheelUp || vk == kWheelDown; }

std::string KeyName(uint8_t vk) {
    for (const Name& n : kNames)
        if (vk && n.vk == vk) return n.name;
    return {};
}

uint8_t ParseName(std::string_view name) {
    for (const Name& n : kNames)
        if (name == n.name) return n.vk;
    return 0;
}

}  // namespace

bool Pressed(uint8_t vk) { return vk && !IsWheel(vk) && (GetAsyncKeyState(int(LiveKey(vk))) & 0x8000); }

const char* Label(int action) { return kActions[action].label; }

uint8_t Key(int action, int slot) {
    std::lock_guard lock(g_bind_lock);
    return g_binds[action][slot];
}

void Bind(int action, uint8_t vk, int slot) {
    std::lock_guard lock(g_bind_lock);
    for (auto& bind : g_binds)
        for (uint8_t& key : bind)
            if (key == vk) key = 0;
    g_binds[action][slot] = vk;
}

void ResetBinds() {
    std::lock_guard lock(g_bind_lock);
    for (int i = 0; i < kActionCount; i++) {
        g_binds[i][0] = kActions[i].first;
        g_binds[i][1] = kActions[i].second;
    }
}

// the defaults stand until a settings file holds binds
const bool g_defaults = (ResetBinds(), true);

std::string KeyLabel(uint8_t vk) {
    UINT live = LiveKey(vk);
    if (live == vk) return KeyName(vk);
    // the top bit flags a dead key
    UINT c = MapVirtualKeyExW(live, MAPVK_VK_TO_CHAR, Layout()) & 0x7FFF;
    return c > ' ' && c < 0x7F ? std::string(1, char(c)) : KeyName(vk);
}

uint8_t PressedKey() {
    for (const Name& n : kNames)
        if (Pressed(n.vk)) return n.vk;
    return 0;
}

bool Listening() {
    if (g_taken || MenuOpen() || console::Open()) return false;
    return input::KeyboardPort() == 0 && GetForegroundWindow() == static_cast<HWND>(app::Window());
}

bool Down(uint8_t vk) {
    if (!Pressed(vk)) {
        g_spent[vk] = false;
        return false;
    }
    return !g_spent[vk] && Listening();
}

bool Held(int action) { return Down(Key(action, 0)) || Down(Key(action, 1)); }

void Spend(uint8_t vk) {
    if (Pressed(vk)) g_spent[vk] = true;
}

void SpendAll() {
    for (const Name& n : kNames) Spend(n.vk);
}

void TakeKeys(bool on) { g_taken = on; }

bool Taken() { return g_taken; }

bool KbmActive() { return g_kbm; }

void NoteKbm(bool active) { g_kbm = active; }

void Load(const void* table) {
    ResetBinds();
    const toml::table* binds = (*static_cast<const toml::table*>(table))["keys"].as_table();
    if (!binds) return;
    std::lock_guard lock(g_bind_lock);
    for (int i = 0; i < kActionCount; i++) {
        std::optional<std::string> v = (*binds)[kActions[i].key].value<std::string>();
        if (!v) continue;
        size_t comma = v->find(',');
        g_binds[i][0] = ParseName(std::string_view(*v).substr(0, comma));
        g_binds[i][1] = comma == std::string::npos ? 0 : ParseName(std::string_view(*v).substr(comma + 1));
    }
}

void Save(void* table) {
    toml::table binds;
    for (int i = 0; i < kActionCount; i++) {
        std::string v = KeyName(Key(i, 0));
        if (Key(i, 1)) v += "," + KeyName(Key(i, 1));
        binds.insert(kActions[i].key, v);
    }
    static_cast<toml::table*>(table)->insert_or_assign("keys", std::move(binds));
}

}  // namespace cod3::keys
