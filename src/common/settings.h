// the game's own settings, beside the runtime's in the settings file
#pragma once

namespace cod3 {

// Call of Duty 2's mouse options and their defaults
struct Settings {
    bool invert_mouse = false;
    bool free_look = true;
    bool smooth_mouse = false;
    float mouse_sensitivity = 5.0f;
};
inline constexpr float kMinSensitivity = 1.0f;
inline constexpr float kMaxSensitivity = 30.0f;

Settings& Get();

// GameInfo load and save
void LoadSettings(const void* table);
void SaveSettings(void* table);

}  // namespace cod3
