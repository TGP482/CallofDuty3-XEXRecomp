#include "common/settings.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include <toml++/toml.hpp>

#include "common/keys.h"
#include "core/diag.h"

namespace cod3 {

Settings& Get() {
    static Settings s;
    return s;
}

void LoadSettings(const void* table) {
    auto& t = *static_cast<const toml::table*>(table);
    Settings& s = Get();
    s.monitor = t["monitor"].value_or(s.monitor);
    s.fps_counter = t["fps_counter"].value_or(s.fps_counter);
    s.colour_blind = std::min(t["colour_blind"].value_or(s.colour_blind), kColourBlindModes - 1);
    s.pc_hud = t["pc_hud"].value_or(s.pc_hud);
    s.hit_indicator = t["hit_indicator"].value_or(s.hit_indicator);
    s.letterbox = t["letterbox"].value_or(s.letterbox);
    s.taa = t["taa"].value_or(s.taa);
    s.fsr = t["fsr"].value_or(s.fsr);
    s.smaa = t["smaa"].value_or(s.smaa);
    s.loading_shaders = t["loading_shaders"].value_or(s.loading_shaders);
    s.ambient_occlusion = std::min(t["ambient_occlusion"].value_or(s.ambient_occlusion), kAoMethods - 1);
    s.draw_distance = std::clamp(t["draw_distance"].value_or(s.draw_distance), 1u, kMaxDrawDistance);
    s.objective_glow = t["objective_glow"].value_or(s.objective_glow);
    s.shadows = t["shadows"].value_or(s.shadows);
    s.dynamic_lights = std::min(t["number_of_dynamic_lights"].value_or(s.dynamic_lights), kMaxDynamicLights);
    s.soften_smoke_edges = t["soften_smoke_edges"].value_or(s.soften_smoke_edges);
    s.corpses = std::clamp(t["number_of_corpses"].value_or(s.corpses), 1u, kMaxCorpses);
    s.grass = t["grass"].value_or(s.grass);
    // Migrate the original boolean if the percentage has not been saved yet.
    auto legacy_dof = t["depth_of_field"].value<bool>();
    int dof_default = legacy_dof ? (*legacy_dof ? 100 : 0) : s.depth_of_field_strength;
    s.depth_of_field_strength = std::clamp(t["depth_of_field_strength"].value_or(dof_default), 0, 100);
    s.field_of_view = std::clamp(t["field_of_view"].value_or(s.field_of_view), kMinFov, kMaxFov);
    int viewmodel_fov = t["viewmodel_field_of_view"].value_or(s.viewmodel_field_of_view);
    s.viewmodel_field_of_view = std::clamp(viewmodel_fov, kMinFov, kMaxFov);
    s.show_blood = t["show_blood"].value_or(s.show_blood);
    s.enable_console = t["enable_console"].value_or(s.enable_console);
    s.achievement_notification = t["achievement_notification"].value_or(s.achievement_notification);
    s.skip_intros = t["skip_intros"].value_or(s.skip_intros);
    s.sprint = t["sprint"].value_or(s.sprint);
    s.music_volume = std::min(t["music_volume"].value_or(s.music_volume), kMaxMusicVolume);
    uint32_t vibration = t["vibration_strength"].value_or(s.vibration_strength);
    s.vibration_strength = std::clamp(vibration, kMinVibration, kMaxVibration);
    s.look_acceleration = t["look_acceleration"].value_or(s.look_acceleration);
    uint32_t last_button = uint32_t(std::size(gyro::kButtonNames) - 1);
    s.gyro.enabled = t["gyro_aiming"].value_or(s.gyro.enabled);
    s.gyro.sensitivity = std::clamp(t["gyro_sensitivity"].value_or(s.gyro.sensitivity), 0.1f, 5.0f);
    s.gyro.axis = std::min(t["gyro_axis"].value_or(s.gyro.axis), uint32_t(gyro::kWorld));
    s.gyro.button = std::min(t["gyro_button"].value_or(s.gyro.button), last_button);
    s.gyro.button_mode = std::min(t["gyro_button_mode"].value_or(s.gyro.button_mode), uint32_t(gyro::kToggle));
    s.invert_mouse = t["invert_mouse"].value_or(s.invert_mouse);
    s.free_look = t["free_look"].value_or(s.free_look);
    s.smooth_mouse = t["smooth_mouse"].value_or(s.smooth_mouse);
    float sensitivity = t["mouse_sensitivity"].value_or(s.mouse_sensitivity);
    s.mouse_sensitivity = std::clamp(sensitivity, kMinSensitivity, kMaxSensitivity);
    // no page turns them off in a release build
    if (diag::kDebug) {
        s.invincibility = t["invincibility"].value_or(s.invincibility);
        s.infinite_ammo = t["infinite_ammo"].value_or(s.infinite_ammo);
    }
    keys::Load(table);
}

void SaveSettings(void* table) {
    auto& t = *static_cast<toml::table*>(table);
    const Settings& s = Get();
    t.insert_or_assign("monitor", s.monitor);
    t.insert_or_assign("fps_counter", s.fps_counter);
    t.insert_or_assign("colour_blind", s.colour_blind);
    t.insert_or_assign("pc_hud", s.pc_hud);
    t.insert_or_assign("hit_indicator", s.hit_indicator);
    t.insert_or_assign("letterbox", s.letterbox);
    t.insert_or_assign("taa", s.taa);
    t.insert_or_assign("fsr", s.fsr);
    t.insert_or_assign("smaa", s.smaa);
    t.insert_or_assign("loading_shaders", s.loading_shaders);
    t.insert_or_assign("ambient_occlusion", s.ambient_occlusion);
    t.insert_or_assign("draw_distance", s.draw_distance);
    t.insert_or_assign("objective_glow", s.objective_glow);
    t.insert_or_assign("shadows", s.shadows);
    t.insert_or_assign("number_of_dynamic_lights", s.dynamic_lights);
    t.insert_or_assign("soften_smoke_edges", s.soften_smoke_edges);
    t.insert_or_assign("number_of_corpses", s.corpses);
    t.insert_or_assign("grass", s.grass);
    t.insert_or_assign("depth_of_field", s.depth_of_field_strength != 0);
    t.insert_or_assign("depth_of_field_strength", s.depth_of_field_strength);
    t.insert_or_assign("field_of_view", s.field_of_view);
    t.insert_or_assign("viewmodel_field_of_view", s.viewmodel_field_of_view);
    t.insert_or_assign("show_blood", s.show_blood);
    t.insert_or_assign("enable_console", s.enable_console);
    t.insert_or_assign("achievement_notification", s.achievement_notification);
    t.insert_or_assign("skip_intros", s.skip_intros);
    t.insert_or_assign("sprint", s.sprint);
    t.insert_or_assign("music_volume", int64_t(s.music_volume));
    t.insert_or_assign("vibration_strength", int64_t(s.vibration_strength));
    t.insert_or_assign("look_acceleration", s.look_acceleration);
    t.insert_or_assign("gyro_aiming", s.gyro.enabled);
    t.insert_or_assign("gyro_sensitivity", std::round(s.gyro.sensitivity * 10.0) / 10.0);
    t.insert_or_assign("gyro_axis", int64_t(s.gyro.axis));
    t.insert_or_assign("gyro_button", int64_t(s.gyro.button));
    t.insert_or_assign("gyro_button_mode", int64_t(s.gyro.button_mode));
    t.insert_or_assign("invert_mouse", s.invert_mouse);
    t.insert_or_assign("free_look", s.free_look);
    t.insert_or_assign("smooth_mouse", s.smooth_mouse);
    t.insert_or_assign("mouse_sensitivity", std::round(s.mouse_sensitivity * 100.0) / 100.0);
    t.insert_or_assign("invincibility", s.invincibility);
    t.insert_or_assign("infinite_ammo", s.infinite_ammo);
    keys::Save(table);
}

}  // namespace cod3
