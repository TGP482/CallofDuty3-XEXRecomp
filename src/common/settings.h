// the game's own settings, beside the runtime's in the settings file
#pragma once
#include <cstdint>
#include <string>

#include "common/gyro.h"

namespace cod3 {

inline constexpr int kStockFov = 65;
inline constexpr int kMinFov = 1;
inline constexpr int kMaxFov = 160;
inline constexpr uint32_t kMaxDrawDistance = 8;
inline constexpr uint32_t kMaxDynamicLights = 8;
inline constexpr uint32_t kMaxCorpses = 64;
inline constexpr uint32_t kColourBlindModes = 4;
inline constexpr uint32_t kAoMethods = 3;  // off, SSAO, GTAO
inline constexpr uint32_t kMinVibration = 10;
inline constexpr uint32_t kMaxVibration = 200;
inline constexpr uint32_t kMaxMusicVolume = 100;

struct Settings {
    std::string monitor;  // its device name, \\.\DISPLAY2; empty the primary
    bool fps_counter = false;
    uint32_t colour_blind = 0;  // off, protanopia, deuteranopia, tritanopia
    bool pc_hud = true;  // Call of Duty 2's PC layout
    bool hit_indicator = true;
    bool letterbox = true;  // the black bars over cutscenes
    bool taa = false;  // in place of MSAA, sharpened by AMD CAS
    bool fsr = false;  // AMD FSR 3 in place of MSAA, the render resolution its input
    bool smaa = false;
    bool loading_shaders = true;  // listed shaders and pipelines build while loading screens hold, else async
    uint32_t ambient_occlusion = 0;  // off, SSAO, GTAO
    uint32_t draw_distance = 1;  // times the game's own
    bool objective_glow = true;
    bool shadows = true;
    uint32_t dynamic_lights = kMaxDynamicLights;
    bool soften_smoke_edges = true;
    uint32_t corpses = 20;
    bool grass = true;
    int depth_of_field_strength = 100;  // 0 off, 100 original blend
    int field_of_view = kStockFov;
    int viewmodel_field_of_view = kStockFov;
    bool show_blood = true;
    bool enable_console = false;
    bool achievement_notification = true;
    bool skip_intros = false;
    bool sprint = false;
    uint32_t music_volume = kMaxMusicVolume;  // percent
    uint32_t vibration_strength = 100;  // percent of the game's rumble
    bool look_acceleration = true;  // the right stick's
    gyro::Settings gyro;  // the controller's gyro turns the view, beside the right stick
    // Call of Duty 2's mouse options and their defaults
    bool invert_mouse = false;
    bool free_look = true;
    bool smooth_mouse = false;
    float mouse_sensitivity = 5.0f;
    // kept, as each level starts the game anew
    bool invincibility = false;
    bool infinite_ammo = false;
};
inline constexpr float kMinSensitivity = 1.0f;
inline constexpr float kMaxSensitivity = 30.0f;

Settings& Get();

// GameInfo load and save
void LoadSettings(const void* table);
void SaveSettings(void* table);

}  // namespace cod3
