// the options panel on F10
#include "common/menu.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <map>
#include <mutex>
#include <span>
#include <string>
#include <vector>

#include <imgui.h>

#include "app/app.h"
#include "audio/xaudio2.h"
#include "common/cheats.h"
#include "common/console.h"
#include "common/gyro.h"
#include "common/image.h"
#include "common/keys.h"
#include "common/monitor.h"
#include "common/mouse.h"
#include "common/panel_colors.h"
#include "common/settings.h"
#include "common/translations.h"
#include "common/win32.h"
#include "core/diag.h"
#include "core/input.h"
#include "d3d/fsr.h"
#include "gpu/backend.h"

namespace cod3 {

namespace {

std::atomic<bool> g_open{false};

constexpr uint32_t kHostApplyDisplay = WM_APP + 1;  // main.cpp's kApplyDisplay

constexpr app::Renderer kRenderers[] = {app::Renderer::D3D12, app::Renderer::D3D11, app::Renderer::Vulkan};
const char* const kRendererNames[] = {"DIRECTX 12", "DIRECTX 11", "VULKAN"};
constexpr uint32_t kAnisoValues[] = {0, 2, 4, 8, 16};
const char* const kAnisoNames[] = {"OFF", "2x", "4x", "8x", "16x"};
constexpr uint32_t kMsaaValues[] = {0, 2, 4, 8};
const char* const kMsaaNames[] = {"OFF", "2x MSAA", "4x MSAA", "8x MSAA"};
const char* const kColourBlindNames[] = {"OFF", "PROTANOPIA", "DEUTERANOPIA", "TRITANOPIA"};
const char* const kAoNames[] = {"OFF", "SSAO", "GTAO"};
constexpr uint32_t kDrawDistances[] = {1, 2, 4, 6, kMaxDrawDistance};
const char* const kDrawDistanceNames[] = {"1x (DEFAULT)", "2x", "4x", "6x", "8x"};
constexpr uint32_t kDynamicLightCounts[] = {0, 2, 4, kMaxDynamicLights};
const char* const kDynamicLightCountNames[] = {"OFF", "LOW", "NORMAL", "HIGH (DEFAULT)"};
constexpr uint32_t kCorpseCounts[] = {3, 5, 10, 20, kMaxCorpses};
const char* const kCorpseCountNames[] = {"TINY", "SMALL", "MEDIUM", "LARGE (DEFAULT)", "INSANE"};
constexpr uint32_t kAudioOutputs[] = {audio::kOutputAuto, audio::kOutputMono, audio::kOutputStereo,
                                      audio::kOutputSurround};
const char* const kAudioOutputNames[] = {"AUTOMATIC", "MONO", "2.0 STEREO", "5.1 SURROUND"};
constexpr uint32_t kDumpFormats[] = {0, 1};
const char* const kDumpFormatNames[] = {"PNG", "DDS"};
constexpr uint32_t kFpsCaps[] = {30, 60, 75, 90, 120, 144, 165, 240, 360, app::kFpsCapRefresh, 0};

const char* LanguageName(uint32_t language) {
    switch (language) {
        case app::kEnglish: return "ENGLISH";
        case app::kFrench: return "FRENCH";
        case app::kGerman: return "GERMAN";
        case app::kItalian: return "ITALIAN";
        case app::kSpanish: return "SPANISH";
        default: return "AUTOMATIC";
    }
}

int StepIndex(int index, int step, int count) {
    if (count <= 0) return 0;
    index = (index + step) % count;
    return index < 0 ? index + count : index;
}

int NearestIndex(const uint32_t* values, int count, uint32_t value) {
    int best = 0;
    uint32_t best_d = UINT32_MAX;
    for (int i = 0; i < count; i++) {
        uint32_t d = values[i] > value ? values[i] - value : value - values[i];
        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    return best;
}

template <size_t N>
int StepTable(const uint32_t (&values)[N], uint32_t& value, int step) {
    int i = NearestIndex(values, int(N), value);
    if (step) {
        i = StepIndex(i, step, int(N));
        value = values[i];
    }
    return i;
}

// value clamped to lo to hi, stepped by inc
int StepRange(int value, int lo, int hi, int inc, int step) {
    int count = (hi - lo) / inc + 1;
    return lo + inc * StepIndex((std::clamp(value, lo, hi) - lo) / inc, step, count);
}

void StepToggle(bool& on, int step, char (&text)[64], const char* yes = "ON", const char* no = "OFF") {
    if (step) on = !on;
    std::snprintf(text, sizeof(text), "%s", on ? yes : no);
}

// one of values, shown by its name
template <size_t N>
void StepValue(const uint32_t (&values)[N], const char* const (&names)[N], uint32_t& value, int step,
               char (&text)[64]) {
    std::snprintf(text, sizeof(text), "%s", names[StepTable(values, value, step)]);
}

// an index into names
template <size_t N>
void StepName(uint32_t& value, const char* const (&names)[N], int step, char (&text)[64]) {
    value = uint32_t(StepIndex(int(std::min<size_t>(value, N - 1)), step, int(N)));
    std::snprintf(text, sizeof(text), "%s", names[value]);
}

enum class Kind : uint8_t { Heading, Value, Bind, Level, Text };

// a settings row only one executable's hooks carry out
enum class Image : uint8_t { Both, Single, Multi };

struct Row {
    Kind kind;
    int id;  // a bind row's action, a level row's index
    const char* label;
    Image image = Image::Both;
};

enum RowId {
    kMonitor,
    kDisplayMode,
    kResolution,
    kRenderResolution,
    kVsync,
    kHdrOutput,
    kMaxFps,
    kFpsCounter,
    kColourBlind,
    kHudScale,
    kHitIndicator,
    kLetterbox,
    kRenderer,
    kShaderCompilation,
    kAntiAliasing,
    kSmaa,
    kAniso,
    kAmbientOcclusion,
    kDrawDistance,
    kObjectiveGlow,
    kShadows,
    kDynamicLights,
    kSmokeEdges,
    kCorpses,
    kGrass,
    kDepthOfField,
    kFieldOfView,
    kViewmodelFieldOfView,
    kShowBlood,
    kEnableConsole,
    kAchievementNotification,
    kSkipIntros,
    kSprint,
    kPauseOnFocusLoss,
    kLanguage,
    kAudioOutput,
    kMusicVolume,
    kPlayer1,  // the four in order, id - kPlayer1 is the player
    kPlayer2,
    kPlayer3,
    kPlayer4,
    kVibration,
    kLookAcceleration,
    kGyroAiming,
    kGyroSensitivity,
    kGyroAxis,
    kGyroButton,
    kGyroButtonMode,
    kGyroCalibrate,
    kTextureReplacement,
    kTextureDumping,
    kDumpFormat,
    kInvertMouse,
    kFreeLook,
    kSmoothMouse,
    kSensitivity,
    kInvincibility,
    kInfiniteAmmo,
    kJoinIp,
};

constexpr Row kSettingsRows[] = {
    {Kind::Heading, -1, "DISPLAY"},
    {Kind::Value, kMonitor, "MONITOR"},
    {Kind::Value, kDisplayMode, "DISPLAY MODE"},
    {Kind::Value, kResolution, "RESOLUTION"},
    {Kind::Value, kRenderResolution, "RENDER RESOLUTION"},
    {Kind::Value, kVsync, "VERTICAL SYNC"},
    {Kind::Value, kHdrOutput, "HDR OUTPUT"},
    {Kind::Value, kMaxFps, "MAX FRAME RATE"},
    {Kind::Value, kFpsCounter, "FPS COUNTER"},
    {Kind::Value, kColourBlind, "COLOUR BLIND MODE"},
    {Kind::Value, kHudScale, "HUD SCALE"},
    {Kind::Value, kHitIndicator, "HIT INDICATOR"},
    {Kind::Value, kLetterbox, "LETTERBOX", Image::Single},
    {Kind::Heading, -1, "GRAPHICS"},
    {Kind::Value, kRenderer, "RENDERER"},
    {Kind::Value, kShaderCompilation, "SHADER COMPILATION", Image::Single},
    {Kind::Value, kAntiAliasing, "ANTI ALIASING"},
    {Kind::Value, kSmaa, "SMAA"},
    {Kind::Value, kAniso, "ANISOTROPIC FILTERING"},
    {Kind::Value, kAmbientOcclusion, "AMBIENT OCCLUSION"},
    {Kind::Value, kDrawDistance, "DRAW DISTANCE"},
    {Kind::Value, kObjectiveGlow, "OBJECTIVE GLOW"},
    {Kind::Value, kShadows, "SHADOWS"},
    {Kind::Value, kDynamicLights, "NUMBER OF DYNAMIC LIGHTS"},
    {Kind::Value, kSmokeEdges, "SOFTEN SMOKE EDGES"},
    {Kind::Value, kCorpses, "NUMBER OF CORPSES", Image::Single},
    {Kind::Value, kGrass, "GRASS"},
    {Kind::Value, kDepthOfField, "DEPTH OF FIELD"},
    {Kind::Heading, -1, "FIELD OF VIEW"},
    {Kind::Value, kFieldOfView, "FIELD OF VIEW"},
    {Kind::Value, kViewmodelFieldOfView, "VIEWMODEL FIELD OF VIEW"},
    {Kind::Heading, -1, "GENERAL"},
    {Kind::Value, kShowBlood, "SHOW BLOOD"},
    {Kind::Value, kEnableConsole, "ENABLE CONSOLE"},
    {Kind::Value, kAchievementNotification, "ACHIEVEMENT NOTIFICATION"},
    {Kind::Value, kSkipIntros, "SKIP INTROS", Image::Single},
    {Kind::Value, kSprint, "SPRINT", Image::Single},
    {Kind::Value, kPauseOnFocusLoss, "PAUSE ON FOCUS LOSS"},
    {Kind::Value, kLanguage, "LANGUAGE"},
    {Kind::Value, kAudioOutput, "AUDIO OUTPUT"},
    {Kind::Value, kMusicVolume, "MUSIC VOLUME"},
    {Kind::Heading, -1, "SYSTEM LINK", Image::Multi},
    {Kind::Text, kJoinIp, "JOIN IP", Image::Multi},
    {Kind::Heading, -1, "INPUT DEVICES"},
    {Kind::Value, kPlayer1, "PLAYER 1"},
    {Kind::Value, kPlayer2, "PLAYER 2"},
    {Kind::Value, kPlayer3, "PLAYER 3"},
    {Kind::Value, kPlayer4, "PLAYER 4"},
    {Kind::Heading, -1, "TEXTURES"},
    {Kind::Value, kTextureReplacement, "TEXTURE REPLACEMENT"},
    {Kind::Value, kTextureDumping, "TEXTURE DUMPING"},
    {Kind::Value, kDumpFormat, "DUMP FORMAT"},
};

constexpr Row kExtendedRows[] = {
    {Kind::Heading, -1, "GENERAL"},
    {Kind::Value, kVibration, "VIBRATION STRENGTH"},
    {Kind::Value, kLookAcceleration, "LOOK ACCELERATION"},
    {Kind::Heading, -1, "GYRO"},
    {Kind::Value, kGyroAiming, "GYRO AIMING"},
    {Kind::Value, kGyroSensitivity, "GYRO SENSITIVITY"},
    {Kind::Value, kGyroAxis, "GYRO AXIS"},
    {Kind::Value, kGyroButton, "GYRO BUTTON"},
    {Kind::Value, kGyroButtonMode, "GYRO BUTTON MODE"},
    {Kind::Value, kGyroCalibrate, "CALIBRATE GYRO"},
};

// Call of Duty 2's options menu, its headings, order and wording
const std::vector<Row>& ControlRows() {
    static const std::vector<Row> rows = [] {
        std::vector<Row> out = {{Kind::Heading, -1, "Look"}, {Kind::Value, kInvertMouse, "Invert Mouse"}};
        auto binds = [&](int first, int end) {
            for (int i = first; i < end; i++) out.push_back({Kind::Bind, i, keys::Label(i)});
        };
        binds(0, keys::kFirstMove);
        out.push_back({Kind::Value, kFreeLook, "Free Look"});
        out.push_back({Kind::Value, kSmoothMouse, "Smooth Mouse"});
        out.push_back({Kind::Value, kSensitivity, "Mouse Sensitivity"});
        out.push_back({Kind::Heading, -1, "Move"});
        binds(keys::kFirstMove, keys::kFirstShoot);
        out.push_back({Kind::Heading, -1, "Shoot"});
        binds(keys::kFirstShoot, keys::kFirstInteract);
        out.push_back({Kind::Heading, -1, "Interact"});
        binds(keys::kFirstInteract, keys::kActionCount);
        return out;
    }();
    return rows;
}

const std::vector<Row>& DebugRows() {
    static const std::vector<Row> rows = [] {
        std::vector<Row> out = {{Kind::Heading, -1, "PLAYER"},
                                {Kind::Value, kInvincibility, "INVINCIBILITY"},
                                {Kind::Value, kInfiniteAmmo, "INFINITE AMMO"},
                                {Kind::Heading, -1, "LEVELS"}};
        for (int i = 0; i < int(std::size(kLevels)); i++) out.push_back({Kind::Level, i, kLevels[i]});
        return out;
    }();
    return rows;
}

const char* const kPages[] = {"RECOMP SETTINGS", "MOUSE AND KEYBOARD", "EXTENDED CONTROLS",
                              kMultiplayer ? "DASHBOARD" : "DEBUG"};
constexpr int kSettingsPage = 0;
constexpr int kControlsPage = 1;
constexpr int kExtendedPage = 2;
constexpr int kLastPage = 3;
constexpr int kDashboardPage = kMultiplayer ? kLastPage : -1;
constexpr int kDebugPage = kMultiplayer ? -1 : kLastPage;

// the debug page is only for debug builds
int PageCount() { return kMultiplayer || diag::kDebug ? int(std::size(kPages)) : kLastPage; }

bool DisplayRow(int id) { return id == kMonitor || id == kDisplayMode || id == kResolution; }
bool WaitsForApply(int id) { return DisplayRow(id) || id == kRenderer; }

std::string g_display_monitor;  // the held monitor, beside the held display settings

// the monitor setting beside s: the held one beside the held display settings
std::string& MonitorSetting(const app::Settings& s) {
    if (&s == &app::Get()) return Get().monitor;
    return g_display_monitor;
}

// the setting's monitor in the list, the primary's index when it is not connected
int MonitorIndex(const std::vector<Display>& list, const std::string& monitor) {
    int primary = 0;
    for (size_t i = 0; i < list.size(); i++) {
        if (list[i].device == monitor) return int(i);
        if (list[i].primary) primary = int(i);
    }
    return primary;
}

// the monitor's modes smallest first, so Left steps down; the primary's for empty
std::vector<app::Mode> Modes(const std::string& monitor) {
    std::vector<app::Mode> out;
    std::wstring device(monitor.begin(), monitor.end());
    const wchar_t* name = device.empty() ? nullptr : device.c_str();
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    for (DWORD i = 0; EnumDisplaySettingsW(name, i, &dm); i++) {
        if (dm.dmBitsPerPel < 32 || dm.dmPelsWidth < 640) continue;
        app::Mode m{dm.dmPelsWidth, dm.dmPelsHeight};
        auto same = [&](const app::Mode& o) { return o.width == m.width && o.height == m.height; };
        if (std::none_of(out.begin(), out.end(), same)) out.push_back(m);
    }
    std::sort(out.begin(), out.end(), [](const app::Mode& a, const app::Mode& b) {
        return a.width != b.width ? a.width < b.width : a.height < b.height;
    });
    return out;
}

// the mode shown on the setting's monitor, stepped first; its desktop mode is kept as 0, which follows the desktop
app::Mode StepResolution(app::Settings& s, int step) {
    static std::map<std::string, std::vector<app::Mode>> cache;
    std::vector<Display> monitors = Displays();
    std::string device;  // the primary when the setting's monitor is not connected
    app::Mode desktop = app::Desktop();
    if (!monitors.empty()) {
        const Display& d = monitors[size_t(MonitorIndex(monitors, MonitorSetting(s)))];
        device = d.device;
        desktop = d.desktop;
    }
    auto [it, fresh] = cache.try_emplace(device);
    if (fresh) it->second = Modes(device);
    const std::vector<app::Mode>& modes = it->second;
    app::Mode m = s.width && s.height ? app::Mode{s.width, s.height} : desktop;
    int i = 0;
    for (size_t k = 0; k < modes.size(); k++) {
        if (modes[k].width == m.width && modes[k].height == m.height) i = int(k);
    }
    if (step && !modes.empty()) {
        m = modes[size_t(StepIndex(i, step, int(modes.size())))];
        bool native = m.width == desktop.width && m.height == desktop.height;
        s.width = native ? 0 : m.width;
        s.height = native ? 0 : m.height;
    }
    return m;
}

// one the PC can't start reads (NOT SUPPORTED); once applied the next frame draws with it
void StepRenderer(app::Settings& s, int step, char (&text)[64]) {
    int count = int(std::size(kRenderers));
    int i = int(std::find(std::begin(kRenderers), std::end(kRenderers), s.renderer) - std::begin(kRenderers));
    i = std::min(i, count - 1);
    if (step) {
        i = StepIndex(i, step, count);
        s.renderer = kRenderers[i];
    }
    const char* note = gpu::Supported(kRenderers[i]) ? "" : " (NOT SUPPORTED)";
    std::snprintf(text, sizeof(text), "%s%s", kRendererNames[i], note);
}

// MSAA's sample counts, then TAA and FSR 3 in single player
void StepAntiAliasing(app::Settings& s, int step, char (&text)[64]) {
    constexpr int kTaa = int(std::size(kMsaaValues));
    constexpr int kFsr = kTaa + 1;
    bool offered = !kMultiplayer;
    int i = NearestIndex(kMsaaValues, kTaa, s.msaa);
    if (offered && Get().taa) i = kTaa;
    if (offered && Get().fsr) i = kFsr;
    if (step) {
        i = StepIndex(i, step, offered ? kFsr + 1 : kTaa);
        Get().taa = i == kTaa;
        Get().fsr = i == kFsr;
        s.msaa = i < kTaa ? kMsaaValues[i] : 0;
    }
    if (i < kTaa) std::snprintf(text, sizeof(text), "%s", kMsaaNames[i]);
    else if (i == kTaa) std::snprintf(text, sizeof(text), "TAA");
    else std::snprintf(text, sizeof(text), "FSR3%s", fsr::StatusNote());
}

// with FSR 3 its range in fives and its modes' percentages, named
constexpr uint32_t kFsrPercents[] = {33, 35, 40, 45, 50, 55, 59, 60, 65, 67, 70, 75, 80, 85, 90, 95, 100};

void StepRenderResolution(app::Settings& s, int step, char (&text)[64]) {
    uint32_t percent = s.render_percent;
    if (fsr::On()) {
        percent = kFsrPercents[StepTable(kFsrPercents, s.render_percent, step)];
        for (const fsr::ModePoint& m : fsr::kModes) {
            if (m.percent != percent) continue;
            std::snprintf(text, sizeof(text), "%u%% %s", percent, m.name);
            return;
        }
    } else if (step) {
        percent = s.render_percent = uint32_t(StepRange(int(s.render_percent), 20, 200, 5, step));
    }
    app::Mode out = StepResolution(s, 0);
    std::snprintf(text, sizeof(text), "%u%% (%ux%u)", percent, out.width * percent / 100, out.height * percent / 100);
}

// Players: split screen takes up to four, single player whoever presses start; players 2 to 4 may be empty

constexpr app::Port kPlayer1Choices[] = {{true, 0},  {true, 1},  {true, 2},  {true, 3}, {true, -1},
                                         {false, 0}, {false, 1}, {false, 2}, {false, 3}};
constexpr app::Port kOtherChoices[] = {{false, -1}, {true, 0},  {true, 1},  {true, 2},  {true, 3},
                                       {true, -1},  {false, 0}, {false, 1}, {false, 2}, {false, 3}};

std::string PortText(const app::Port& p) {
    if (p.keyboard && p.pad >= 0) return "KEYBOARD + CONTROLLER " + std::to_string(p.pad + 1);
    if (p.keyboard) return "KEYBOARD";
    if (p.pad >= 0) return "CONTROLLER " + std::to_string(p.pad + 1);
    return "NOT CONNECTED";
}

bool SamePort(const app::Port& a, const app::Port& b) { return a.keyboard == b.keyboard && a.pad == b.pad; }

// a port's devices without those a choice takes
app::Port Without(app::Port p, const app::Port& choice) {
    if (choice.keyboard) p.keyboard = false;
    if (choice.pad >= 0 && choice.pad == p.pad) p.pad = -1;
    return p;
}

bool Empty(const app::Port& p) { return !p.keyboard && p.pad < 0; }

// a choice takes its devices from the other players; one that leaves player 1 none hands it the chooser's old ones,
// and is refused when that leaves none, as single player's menus answer to player 1
bool SetPlayer(app::Settings& s, int player, const app::Port& choice) {
    app::Port next[app::kPorts];
    for (int i = 0; i < app::kPorts; i++) next[i] = i == player ? choice : Without(s.players[i], choice);
    if (Empty(next[0])) next[0] = Without(s.players[player], choice);
    if (Empty(next[0])) return false;
    std::copy(std::begin(next), std::end(next), s.players);
    return true;
}

// automatic, then the languages the release ships; the game reads it at boot
void StepLanguage(app::Settings& s, int step, char (&text)[64]) {
    std::vector<uint32_t> list = {0};
    list.insert(list.end(), app::Languages().begin(), app::Languages().end());
    // a language only another release ships shows as the one it falls back to
    uint32_t shown = s.language;
    if (std::find(list.begin(), list.end(), shown) == list.end()) shown = app::ResolveLanguage(shown);
    int i = int(std::find(list.begin(), list.end(), shown) - list.begin());
    if (step) shown = s.language = list[size_t(StepIndex(i, step, int(list.size())))];
    bool restart = app::ResolveLanguage(shown) != app::BootLanguage();
    std::snprintf(text, sizeof(text), restart ? "%s (RESTART)" : "%s", LanguageName(shown));
}

// an unplugged controller is left out unless the player has it now; a refused choice is stepped past
void StepPlayer(app::Settings& s, int player, int step, char (&text)[64]) {
    std::span<const app::Port> choices = player ? std::span<const app::Port>(kOtherChoices) : kPlayer1Choices;
    std::vector<app::Port> list;
    int i = 0;
    for (const app::Port& c : choices) {
        bool current = SamePort(c, s.players[player]);
        if (current) i = int(list.size());
        if (current || c.pad < 0 || input::PadConnected(c.pad)) list.push_back(c);
    }
    for (int tries = 1; step && tries < int(list.size()); tries++) {
        i = StepIndex(i, step, int(list.size()));
        if (SetPlayer(s, player, list[size_t(i)])) break;
    }
    const app::Port& now = s.players[player];
    bool unplugged = now.pad >= 0 && !input::PadConnected(now.pad);
    std::snprintf(text, sizeof(text), unplugged ? "%s (UNPLUGGED)" : "%s", PortText(now).c_str());
}

void StepFov(int& fov, int step, char (&text)[64]) {
    if (step) fov = StepRange(fov, kMinFov, kMaxFov, 1, step);
    std::snprintf(text, sizeof(text), fov == kStockFov ? "%d (DEFAULT)" : "%d", fov);
}

// 1.0 to 30.0 in steps of 0.1
void StepSensitivity(int step, char (&text)[64]) {
    float& value = Get().mouse_sensitivity;
    int tenths = StepRange(int(std::lround(value * 10)), int(kMinSensitivity * 10), int(kMaxSensitivity * 10), 1, step);
    if (step) value = float(tenths) / 10.0f;
    std::snprintf(text, sizeof(text), "%.1f", float(tenths) / 10.0f);
}

// 0.1 to 5.0 in steps of 0.1
void StepGyroSensitivity(int step, char (&text)[64]) {
    float& value = Get().gyro.sensitivity;
    if (step) value = float(StepRange(int(std::lround(value * 10.0f)), 1, 50, 1, step)) / 10.0f;
    std::snprintf(text, sizeof(text), "%.1f", value);
}

// a step starts it; the drift is taken once a gyro reports and the controller lies still
void StepGyroCalibrate(int step, char (&text)[64]) {
    if (step) gyro::StartCalibration();
    const char* shown = "START";
    if (gyro::Calibrating()) shown = gyro::Found() ? "KEEP STILL" : "NO GYRO FOUND";
    std::snprintf(text, sizeof(text), "%s", shown);
}

// the monitor shown, stepped first; another monitor starts on its own desktop mode
void StepMonitor(int step, app::Settings& s, char (&text)[64]) {
    std::vector<Display> list = Displays();
    if (list.empty()) {
        std::snprintf(text, sizeof(text), "PRIMARY");
        return;
    }
    int current = MonitorIndex(list, MonitorSetting(s));
    int i = StepIndex(current, step, int(list.size()));
    const Display& d = list[size_t(i)];
    if (step && i != current) {
        MonitorSetting(s) = d.device;
        s.width = 0;
        s.height = 0;
    }
    const char* format = d.primary ? "%d: %ux%u (PRIMARY)" : "%d: %ux%u";
    std::snprintf(text, sizeof(text), format, d.number, d.desktop.width, d.desktop.height);
}

void StepDisplayMode(app::Settings& s, int step, char (&text)[64]) {
    static const char* const kModes[] = {"FULLSCREEN", "BORDERLESS", "WINDOWED"};
    uint32_t mode = uint32_t(s.display_mode);
    StepName(mode, kModes, step, text);
    if (step) s.display_mode = app::DisplayMode(mode);
}

void StepHdr(app::Settings& s, int step, char (&text)[64]) {
    if (gpu::HdrOn()) StepToggle(s.hdr_output, step, text);
    else std::snprintf(text, sizeof(text), "NOT SUPPORTED");
}

void StepMaxFps(app::Settings& s, int step, char (&text)[64]) {
    uint32_t cap = kFpsCaps[StepTable(kFpsCaps, s.fps_cap, step)];
    if (cap == app::kFpsCapRefresh) std::snprintf(text, sizeof(text), "REFRESH RATE");
    else if (cap) std::snprintf(text, sizeof(text), "%u", cap);
    else std::snprintf(text, sizeof(text), "UNLIMITED");
}

void StepAudioOutput(app::Settings& s, int step, char (&text)[64]) {
    StepValue(kAudioOutputs, kAudioOutputNames, s.audio_output, step, text);
    if (step && &s == &app::Get()) audio::SetOutputMode(s.audio_output);
}

void StepMusicVolume(int step, char (&text)[64]) {
    uint32_t& v = Get().music_volume;
    v = uint32_t(std::clamp(int(v) + step * options::kSliderStep, 0, int(kMaxMusicVolume)));
    std::snprintf(text, sizeof(text), "%u%%", v);
}

void StepVibration(int step, char (&text)[64]) {
    uint32_t& v = Get().vibration_strength;
    if (step) v = uint32_t(StepRange(int(v), int(kMinVibration), int(kMaxVibration), 10, step));
    std::snprintf(text, sizeof(text), v == 100 ? "%u%% (DEFAULT)" : "%u%%", v);
}

void StepRow(int id, int step, app::Settings& s, char (&text)[64]) {
    Settings& g = Get();
    switch (id) {
        case kMonitor: return StepMonitor(step, s, text);
        case kDisplayMode: return StepDisplayMode(s, step, text);
        case kResolution: {
            app::Mode m = StepResolution(s, step);
            std::snprintf(text, sizeof(text), "%ux%u", m.width, m.height);
            return;
        }
        case kRenderResolution: return StepRenderResolution(s, step, text);
        case kVsync: return StepToggle(s.vsync, step, text);
        case kHdrOutput: return StepHdr(s, step, text);
        case kMaxFps: return StepMaxFps(s, step, text);
        case kFpsCounter: return StepToggle(g.fps_counter, step, text);
        case kColourBlind: return StepName(g.colour_blind, kColourBlindNames, step, text);
        case kHudScale: return StepToggle(g.pc_hud, step, text, "PC", "CONSOLE");
        case kHitIndicator: return StepToggle(g.hit_indicator, step, text);
        case kLetterbox: return StepToggle(g.letterbox, step, text);
        case kRenderer: return StepRenderer(s, step, text);
        case kShaderCompilation: return StepToggle(g.loading_shaders, step, text, "LOADING SCREENS", "ASYNC");
        case kAntiAliasing: return StepAntiAliasing(s, step, text);
        case kSmaa: return StepToggle(g.smaa, step, text);
        case kAniso: return StepValue(kAnisoValues, kAnisoNames, s.aniso, step, text);
        case kAmbientOcclusion: return StepName(g.ambient_occlusion, kAoNames, step, text);
        case kDrawDistance: return StepValue(kDrawDistances, kDrawDistanceNames, g.draw_distance, step, text);
        case kObjectiveGlow: return StepToggle(g.objective_glow, step, text);
        case kShadows: return StepToggle(g.shadows, step, text, "YES", "NO");
        case kDynamicLights:
            return StepValue(kDynamicLightCounts, kDynamicLightCountNames, g.dynamic_lights, step, text);
        case kSmokeEdges: return StepToggle(g.soften_smoke_edges, step, text, "EVERYTHING", "OFF");
        case kCorpses: return StepValue(kCorpseCounts, kCorpseCountNames, g.corpses, step, text);
        case kGrass: return StepToggle(g.grass, step, text, "YES", "NO");
        case kDepthOfField: return StepToggle(g.depth_of_field, step, text, "YES", "NO");
        case kFieldOfView: return StepFov(g.field_of_view, step, text);
        case kViewmodelFieldOfView: return StepFov(g.viewmodel_field_of_view, step, text);
        case kShowBlood: return StepToggle(g.show_blood, step, text, "YES", "NO");
        case kEnableConsole: return StepToggle(g.enable_console, step, text, "YES", "NO");
        case kAchievementNotification: return StepToggle(g.achievement_notification, step, text);
        case kSkipIntros: return StepToggle(g.skip_intros, step, text);
        case kSprint: return StepToggle(g.sprint, step, text);
        case kPauseOnFocusLoss: return StepToggle(s.pause_on_focus_loss, step, text);
        case kLanguage: return StepLanguage(s, step, text);
        case kAudioOutput: return StepAudioOutput(s, step, text);
        case kMusicVolume: return StepMusicVolume(step, text);
        case kPlayer1:
        case kPlayer2:
        case kPlayer3:
        case kPlayer4: return StepPlayer(s, id - kPlayer1, step, text);
        case kVibration: return StepVibration(step, text);
        case kLookAcceleration: return StepToggle(g.look_acceleration, step, text);
        case kGyroAiming: return StepToggle(g.gyro.enabled, step, text);
        case kGyroSensitivity: return StepGyroSensitivity(step, text);
        case kGyroAxis: return StepName(g.gyro.axis, gyro::kAxisNames, step, text);
        case kGyroButton: return StepName(g.gyro.button, gyro::kButtonNames, step, text);
        case kGyroButtonMode: return StepName(g.gyro.button_mode, gyro::kButtonModeNames, step, text);
        case kGyroCalibrate: return StepGyroCalibrate(step, text);
        case kTextureReplacement: return StepToggle(s.custom_textures, step, text);
        case kTextureDumping: return StepToggle(s.dump_textures, step, text);
        case kDumpFormat: return StepValue(kDumpFormats, kDumpFormatNames, s.texture_dump_format, step, text);
        case kInvertMouse: return StepToggle(g.invert_mouse, step, text, "Yes", "No");
        case kFreeLook: return StepToggle(g.free_look, step, text, "Yes", "No");
        case kSmoothMouse: return StepToggle(g.smooth_mouse, step, text, "Yes", "No");
        case kSensitivity: return StepSensitivity(step, text);
        case kInvincibility: return StepToggle(g.invincibility, step, text);
        case kInfiniteAmmo: return StepToggle(g.infinite_ammo, step, text);
    }
}

void Changed(bool display) {
    if (display) app::ApplyDisplay();
    app::Save();
}

// on a copy of the settings a step is only shown, not saved
std::string RowText(int id, int step, app::Settings& s = app::Get()) {
    char text[64] = "";
    StepRow(id, step, s, text);
    if (step && &s == &app::Get()) Changed(DisplayRow(id));
    return text;
}

void RestoreDefaults() {
    const app::Settings def;
    app::Settings& s = app::Get();
    s.display_mode = def.display_mode;
    s.width = def.width;
    s.height = def.height;
    s.render_percent = def.render_percent;
    s.vsync = def.vsync;
    s.hdr_output = def.hdr_output;
    s.fps_cap = def.fps_cap;
    s.renderer = def.renderer;
    s.msaa = def.msaa;
    s.aniso = def.aniso;
    s.pause_on_focus_loss = def.pause_on_focus_loss;
    s.language = def.language;
    s.audio_output = def.audio_output;
    audio::SetOutputMode(s.audio_output);
    std::copy(std::begin(def.players), std::end(def.players), s.players);
    s.custom_textures = def.custom_textures;
    s.dump_textures = def.dump_textures;
    s.texture_dump_format = def.texture_dump_format;
    // the other pages' settings stay
    Settings g;
    const Settings& now = Get();
    g.vibration_strength = now.vibration_strength;
    g.look_acceleration = now.look_acceleration;
    g.gyro = now.gyro;
    g.invert_mouse = now.invert_mouse;
    g.free_look = now.free_look;
    g.smooth_mouse = now.smooth_mouse;
    g.mouse_sensitivity = now.mouse_sensitivity;
    g.invincibility = now.invincibility;
    g.infinite_ammo = now.infinite_ammo;
    Get() = g;
    Changed(true);
}

void SetDefaultControls() {
    const Settings def;
    Get().invert_mouse = def.invert_mouse;
    Get().free_look = def.free_look;
    Get().smooth_mouse = def.smooth_mouse;
    Get().mouse_sensitivity = def.mouse_sensitivity;
    keys::ResetBinds();
    Changed(false);
}

void SetDefaultExtended() {
    const Settings def;
    Get().vibration_strength = def.vibration_strength;
    Get().look_acceleration = def.look_acceleration;
    Get().gyro = def.gyro;
    Changed(false);
}

// Panel

void Section(const char* title) {
    float em = ImGui::GetFontSize();
    ImGui::Dummy(ImVec2(0, em * 0.5f));
    ImGui::PushStyleColor(ImGuiCol_Text, kHeading);
    ImGui::TextUnformatted(Translate(title).c_str());
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Dummy(ImVec2(0, em * 0.2f));
}

constexpr float kValueEms = 12.0f;  // the value column's width

// label left, arrows and value right, the row is the only nav stop; a focused row's text takes the lit colour
int OptionRow(const char* label, const char* value) {
    const ImGuiStyle& style = ImGui::GetStyle();
    float em = ImGui::GetFontSize();
    float row_w = ImGui::GetContentRegionAvail().x;
    float row_h = ImGui::GetFrameHeight();
    float value_w = em * kValueEms;
    float block_w = row_h * 2 + value_w + style.ItemSpacing.x * 2;
    float row_x = ImGui::GetCursorPosX();
    float row_y = ImGui::GetCursorPosY();
    ImGui::PushID(label);
    int step = 0;
    ImGui::Selectable("##row", false, ImGuiSelectableFlags_AllowOverlap, ImVec2(row_w, row_h));
    bool lit = ImGui::IsItemFocused();
    if (lit) {
        ImGui::GetWindowDrawList()->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                                  ImGui::GetColorU32(ImGuiCol_Header));
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft)) step = -1;
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight)) step = 1;
    }
    ImU32 text_colour = ImGui::GetColorU32(lit ? kLitText : kText);
    ImGui::SetCursorPos(ImVec2(row_x + style.ItemInnerSpacing.x, row_y));
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, text_colour);
    ImGui::TextUnformatted(Translate(label).c_str());
    ImGui::PopStyleColor();
    ImGui::PushItemFlag(ImGuiItemFlags_NoNav | ImGuiItemFlags_ButtonRepeat, true);  // held arrows keep stepping
    float block_x = row_x + row_w - block_w;
    ImGui::SetCursorPos(ImVec2(block_x, row_y));
    if (ImGui::ArrowButton("##dec", ImGuiDir_Left)) step = -1;
    float value_x = block_x + row_h + style.ItemSpacing.x;
    std::string shown = Translate(value);
    float pad = (value_w - ImGui::CalcTextSize(shown.c_str()).x) * 0.5f;
    ImGui::SetCursorPos(ImVec2(value_x + std::max(pad, 0.0f), row_y));
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, text_colour);
    ImGui::TextUnformatted(shown.c_str());
    ImGui::PopStyleColor();
    ImGui::SetCursorPos(ImVec2(value_x + value_w + style.ItemSpacing.x, row_y));
    if (ImGui::ArrowButton("##inc", ImGuiDir_Right)) step = 1;
    ImGui::PopItemFlag();
    ImGui::PopID();
    // an item, not a cursor move, so the child window grows to the row
    ImGui::SetCursorPos(ImVec2(row_x, row_y));
    ImGui::Dummy(ImVec2(row_w, row_h));
    return step;
}

// label left, the setting typed where the arrows and value sit, saved as each key changes it
void TextRow(const char* label, std::string& setting, ImGuiInputTextFlags flags = 0) {
    char typed[64];
    std::snprintf(typed, sizeof(typed), "%s", setting.c_str());
    const ImGuiStyle& style = ImGui::GetStyle();
    float row_w = ImGui::GetContentRegionAvail().x;
    float row_h = ImGui::GetFrameHeight();
    float box_w = row_h * 2 + ImGui::GetFontSize() * kValueEms + style.ItemSpacing.x * 2;
    float row_x = ImGui::GetCursorPosX();
    float row_y = ImGui::GetCursorPosY();
    ImGui::SetCursorPos(ImVec2(row_x + style.ItemInnerSpacing.x, row_y));
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, kText);
    ImGui::TextUnformatted(Translate(label).c_str());
    ImGui::PopStyleColor();
    ImGui::SetCursorPos(ImVec2(row_x + row_w - box_w, row_y));
    ImGui::SetNextItemWidth(box_w);
    ImGui::PushID(label);
    if (ImGui::InputText("##text", typed, sizeof(typed), flags)) {
        setting = typed;
        Changed(false);
    }
    ImGui::PopID();
}

// a row that is picked, with Enter or a click
bool LevelRow(const char* label) {
    ImVec2 size(ImGui::GetContentRegionAvail().x, ImGui::GetFrameHeight());
    ImVec2 at = ImGui::GetCursorPos();
    ImGui::PushID(label);
    bool picked = ImGui::Selectable("##row", false, 0, size);
    bool lit = ImGui::IsItemFocused();
    if (lit) {
        ImGui::GetWindowDrawList()->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                                  ImGui::GetColorU32(ImGuiCol_Header));
    }
    ImGui::PopID();
    ImGui::SetCursorPos(ImVec2(at.x + ImGui::GetStyle().ItemInnerSpacing.x, at.y));
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, lit ? kLitText : kText);
    ImGui::TextUnformatted(label);
    ImGui::PopStyleColor();
    ImGui::SetCursorPos(at);
    ImGui::Dummy(size);
    return picked;
}

// this image's, without LANGUAGE on a release that ships one
std::span<const Row> SettingsRows() {
    static const std::vector<Row> rows = [] {
        std::vector<Row> out;
        for (const Row& r : kSettingsRows) {
            bool other_image = r.image == (kMultiplayer ? Image::Single : Image::Multi);
            bool lone_language = r.id == kLanguage && app::Languages().size() < 2;
            if (!other_image && !lone_language) out.push_back(r);
        }
        return out;
    }();
    return rows;
}

std::span<const Row> PageRows(int page) {
    if (page == kSettingsPage) return SettingsRows();
    if (page == kControlsPage) return ControlRows();
    if (page == kExtendedPage) return kExtendedRows;
    if (page == kDebugPage) return DebugRows();
    return {};
}

int g_page = kSettingsPage;

// the bind row being set, -1 when idle; the keys that started it must be released before a press binds
std::atomic<int> g_capture{-1};
int g_capture_slot = 0;  // its box: 0 the key, 1 the alternate
bool g_capture_armed = false;
int g_capture_done = 0;  // frame of the last bind, so the key that bound starts no other
int g_hovered_box = -1;  // a box holding a key under the mouse or focused, this frame

bool CaptureSettled() { return g_capture < 0 && ImGui::GetFrameCount() > g_capture_done + 1; }

// the action's key and its alternate as their boxes show them, the alternate blank when there is none
std::array<std::string, 2> KeyBoxes(int action) {
    std::string first = keys::KeyLabel(keys::Key(action, 0));
    return {first.empty() ? "Unbound" : first, keys::KeyLabel(keys::Key(action, 1))};
}

constexpr float kKeyBoxEms = 10.0f;  // a key box's width, two to a row

// label left, the key and its alternate in boxes ending where the other rows' values do; Enter or a click on a box
// returns it, a right click or Delete on it sets cleared
int BindRow(const char* label, const std::array<std::string, 2>& keys, int capturing, int& cleared) {
    const ImGuiStyle& style = ImGui::GetStyle();
    float em = ImGui::GetFontSize();
    float row_w = ImGui::GetContentRegionAvail().x;
    float row_h = ImGui::GetFrameHeight();
    float row_x = ImGui::GetCursorPosX();
    float row_y = ImGui::GetCursorPosY();
    float value_end = row_x + row_w - row_h - style.ItemSpacing.x;  // left of OptionRow's right arrow
    float box_w = em * kKeyBoxEms;
    int pressed = -1;
    ImGui::PushID(label);
    ImGui::SetCursorPos(ImVec2(row_x + style.ItemInnerSpacing.x, row_y));
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(Translate(label).c_str());
    for (int i = 0; i < 2; i++) {
        float x = value_end - float(2 - i) * box_w - float(1 - i) * style.ItemSpacing.x;
        ImGui::SetCursorPos(ImVec2(x, row_y));
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##key", ImVec2(box_w, row_h))) pressed = i;
        bool focused = ImGui::IsItemFocused();
        bool hovered = ImGui::IsItemHovered();
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right) || (focused && ImGui::IsKeyPressed(ImGuiKey_Delete, false)))
            cleared = i;
        if ((hovered || focused) && !keys[i].empty() && keys[i] != "Unbound") g_hovered_box = i;
        bool lit = capturing == i || focused || hovered;
        ImGui::GetWindowDrawList()->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                                  ImGui::GetColorU32(lit ? ImGuiCol_Header : ImGuiCol_FrameBg));
        std::string value = Translate(capturing == i ? "Press a key" : keys[i]);
        float pad = (box_w - ImGui::CalcTextSize(value.c_str()).x) * 0.5f;
        ImGui::SetCursorPos(ImVec2(x + std::max(pad, 0.0f), row_y));
        ImGui::AlignTextToFramePadding();
        ImGui::PushStyleColor(ImGuiCol_Text, lit ? kLitText : kText);
        ImGui::TextUnformatted(value.c_str());
        ImGui::PopStyleColor();
        ImGui::PopID();
    }
    ImGui::PopID();
    ImGui::SetCursorPos(ImVec2(row_x, row_y));
    ImGui::Dummy(ImVec2(row_w, row_h));
    return pressed;
}

// Escape cancels, any other bindable key, mouse button or wheel notch binds; notches scrolling the panel reach no
// bind and not the game
void PollCapture() {
    int notches = TakeWheel();
    int action = g_capture;
    if (action < 0) return;
    uint8_t vk = keys::PressedKey();
    if (notches) vk = notches > 0 ? keys::kWheelUp : keys::kWheelDown;
    if (!g_capture_armed) {
        g_capture_armed = vk == 0;
        return;
    }
    if (!vk) return;
    if (vk != VK_ESCAPE) {
        keys::Bind(action, vk, g_capture_slot);
        app::Save();
    }
    g_capture = -1;
    g_capture_done = ImGui::GetFrameCount();
}

void DrawBind(const Row& r) {
    int cleared = -1;
    int box = BindRow(r.label, KeyBoxes(r.id), g_capture == r.id ? g_capture_slot : -1, cleared);
    // a Delete that answered a capture is no clear
    if (!CaptureSettled()) return;
    if (box >= 0) {
        g_capture_slot = box;
        g_capture_armed = false;
        g_capture = r.id;
    } else if (cleared >= 0) {
        keys::Bind(r.id, 0, cleared);
        app::Save();
    }
}

// the monitor, display mode, resolution and renderer wait for Apply; closing drops them
bool g_display_held = false;
app::Settings g_display;

bool DisplayDiffers() {
    const app::Settings& s = app::Get();
    return g_display_monitor != Get().monitor || g_display.display_mode != s.display_mode ||
           g_display.width != s.width || g_display.height != s.height;
}

void HoldDisplay(int id, int step) {
    const app::Settings& s = app::Get();
    if (!g_display_held) {
        g_display_monitor = Get().monitor;
        g_display.display_mode = s.display_mode;
        g_display.width = s.width;
        g_display.height = s.height;
        g_display.renderer = s.renderer;
    }
    RowText(id, step, g_display);
    g_display_held = DisplayDiffers() || g_display.renderer != s.renderer;
}

void Apply() {
    app::Settings& s = app::Get();
    bool display = DisplayDiffers();
    Get().monitor = g_display_monitor;
    s.display_mode = g_display.display_mode;
    s.width = g_display.width;
    s.height = g_display.height;
    s.renderer = g_display.renderer;
    g_display_held = false;
    Changed(display);
}

std::string ShownText(int id) { return RowText(id, 0, g_display_held && WaitsForApply(id) ? g_display : app::Get()); }

void StepShown(int id, int step) {
    if (WaitsForApply(id)) HoldDisplay(id, step);
    else RowText(id, step);
}

void DrawRows(int page) {
    for (const Row& r : PageRows(page)) {
        if (r.kind == Kind::Heading) {
            Section(r.label);
            continue;
        }
        if (r.kind == Kind::Bind) {
            DrawBind(r);
            continue;
        }
        if (r.kind == Kind::Text) {
            TextRow(r.label, app::Get().join_ip);
            continue;
        }
        if (r.kind == Kind::Level) {
            ImGui::BeginDisabled(!CanLoadLevel());
            if (LevelRow(r.label)) {
                LoadLevel(r.id);
                ToggleMenu();
            }
            ImGui::EndDisabled();
            continue;
        }
        int step = OptionRow(r.label, ShownText(r.id).c_str());
        if (step) StepShown(r.id, step);
    }
}

// CONNECT stays grey until the SDK can link players
void DrawDashboard() {
    app::Settings& s = app::Get();
    Section("SERVER");
    TextRow("SERVER NAME", s.server_name);
    TextRow("PASSWORD", s.server_password, ImGuiInputTextFlags_Password);
    ImGui::BeginDisabled();
    LevelRow(Translate("CONNECT").c_str());
    ImGui::EndDisabled();
    Section("PLAYERS");
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetStyle().ItemInnerSpacing.x);
    ImGui::PushStyleColor(ImGuiCol_Text, kDim);
    ImGui::TextUnformatted(Translate("NOT CONNECTED").c_str());
    ImGui::PopStyleColor();
}

// Set Default Controls, asked and answered in the footer
enum class Reset { Idle, Ask, Done };
Reset g_reset = Reset::Idle;

// one tab a page, as wide as they share the line; LB / RB step them
void DrawTabs() {
    int shown = g_page;
    int count = PageCount();
    int step = ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false) - ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false);
    bool set = step != 0 && CaptureSettled();
    if (set) g_page = StepIndex(g_page, step, count);
    ImGui::PushStyleColor(ImGuiCol_Tab, kTab);
    ImGui::PushStyleColor(ImGuiCol_TabHovered, kTabHovered);
    ImGui::PushStyleColor(ImGuiCol_TabSelected, kHighlight);
    ImGui::PushStyleColor(ImGuiCol_TabSelectedOverline, kHeading);
    ImGui::PushStyleVar(ImGuiStyleVar_TabRounding, 0.0f);
    if (ImGui::BeginTabBar("##pages")) {
        float gaps = ImGui::GetStyle().ItemInnerSpacing.x * float(count - 1);
        float w = (ImGui::GetContentRegionAvail().x - gaps) / float(count);
        for (int i = 0; i < count; i++) {
            ImGui::SetNextItemWidth(w);
            ImGui::PushStyleColor(ImGuiCol_Text, i == g_page ? kLitText : kText);
            std::string tab = Translate(kPages[i]) + "###" + kPages[i];
            if (ImGui::BeginTabItem(tab.c_str(), nullptr, set && i == g_page ? ImGuiTabItemFlags_SetSelected : 0)) {
                if (!set && i != g_page) g_page = i;
                ImGui::EndTabItem();
            }
            ImGui::PopStyleColor();
        }
        ImGui::EndTabBar();
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(4);
    if (g_page == shown) return;
    g_capture = -1;
    g_reset = Reset::Idle;
}

// right aligned buttons; the one pressed, -1 for none
int Buttons(std::span<const char* const> labels, float width) {
    float gap = ImGui::GetStyle().ItemSpacing.x;
    float pad = ImGui::GetContentRegionAvail().x - float(labels.size()) * (width + gap) + gap;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(pad, 0.0f));
    int pressed = -1;
    for (int i = 0; i < int(labels.size()); i++) {
        if (i) ImGui::SameLine();
        if (ImGui::Button(Translate(labels[size_t(i)]).c_str(), ImVec2(width, 0))) pressed = i;
    }
    return pressed;
}

void DrawControlsButtons() {
    static const char* const kAsk[] = {"Yes", "No"};
    static const char* const kIdle[] = {"Back", "Set Default Controls"};
    bool ask = g_reset == Reset::Ask;
    int pressed = Buttons(ask ? kAsk : kIdle, ImGui::GetFontSize() * 14);
    if (pressed < 0) return;
    g_capture = -1;
    if (ask) {
        g_reset = pressed == 0 ? Reset::Done : Reset::Idle;
        if (pressed == 0) SetDefaultControls();
    } else if (pressed == 0) {
        ToggleMenu();
    } else {
        g_reset = Reset::Ask;
    }
}

const char* Hint() {
    if (g_reset == Reset::Ask) return "Each setting will be restored to its default value. Are you sure?";
    if (g_reset == Reset::Done) return "Your controls are now set to their original default values.";
    if (g_capture >= 0) return "Press a key or mouse button to bind, Escape cancels";
    if (g_page == kControlsPage && g_hovered_box >= 0) return "Right click or Delete clears the key";
    if (g_page == kDashboardPage) return "Players who type the same server name and password meet";
    if (g_page == kDebugPage) {
        return CanLoadLevel() ? "Enter loads a level, Left and Right change, Escape closes"
                              : "Levels load from the main menu on, not at the title screen";
    }
    return "Up and Down select, Left and Right change, Escape closes";
}

void DrawFooter() {
    float em = ImGui::GetFontSize();
    ImGui::Separator();
    ImGui::PushStyleColor(ImGuiCol_Text, kDim);
    ImGui::TextUnformatted(Translate(Hint()).c_str());
    ImGui::PopStyleColor();
    if (g_page == kControlsPage) return DrawControlsButtons();
    float bw = em * 8;
    if (g_page == kDebugPage || g_page == kDashboardPage) {
        static const char* const kBack[] = {"Back"};
        if (Buttons(kBack, bw) == 0) ToggleMenu();
        return;
    }
    float buttons_pad = ImGui::GetContentRegionAvail().x - bw * 3 - ImGui::GetStyle().ItemSpacing.x * 2;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(buttons_pad, 0.0f));
    if (ImGui::Button(Translate("Back").c_str(), ImVec2(bw, 0))) ToggleMenu();
    ImGui::SameLine();
    if (ImGui::Button(Translate("Defaults").c_str(), ImVec2(bw, 0))) {
        g_display_held = false;
        if (g_page == kExtendedPage) SetDefaultExtended();
        else RestoreDefaults();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!g_display_held);
    if (ImGui::Button(Translate("Apply").c_str(), ImVec2(bw, 0))) Apply();
    ImGui::EndDisabled();
}

void DrawPanel() {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    float em = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(em * 50, em * 32), ImGuiCond_Always);
    for (const auto& [col, color] : kPanelColors) ImGui::PushStyleColor(col, color);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em * 1.6f, em * 1.2f));
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar;
    if (ImGui::Begin("##settings", nullptr, kFlags)) {
        std::string title = Translate("SETTINGS");
        float title_pad = (ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(title.c_str()).x) * 0.5f;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(title_pad, 0.0f));
        ImGui::TextUnformatted(title.c_str());
        DrawTabs();
        float footer = ImGui::GetTextLineHeightWithSpacing() + ImGui::GetFrameHeightWithSpacing() + em;
        ImGui::BeginChild("##rows", ImVec2(0, -footer), ImGuiChildFlags_NavFlattened);
        g_hovered_box = -1;
        if (g_page == kDashboardPage) DrawDashboard();
        else DrawRows(g_page);
        ImGui::EndChild();
        DrawFooter();
    }
    ImGui::End();
    ImGui::PopStyleVar(4);
    ImGui::PopStyleColor(int(std::size(kPanelColors)));
}

}  // namespace

std::vector<options::Row> options::Rows(Page page) {
    static constexpr int kPageOf[] = {kSettingsPage, kControlsPage, kExtendedPage};
    std::vector<options::Row> out;
    for (const auto& r : PageRows(kPageOf[int(page)])) {
        options::Row::Kind kind = options::Row::Value;
        if (r.kind == Kind::Heading) kind = options::Row::Heading;
        if (r.kind == Kind::Bind) kind = options::Row::Bind;
        out.push_back({kind, r.id, r.label});
    }
    return out;
}

std::string options::Text(const options::Row& row) {
    std::lock_guard lock(app::UiLock());
    if (row.kind == options::Row::Heading) return {};
    if (row.kind == options::Row::Value) return ShownText(row.id);
    std::array<std::string, 2> keys = KeyBoxes(row.id);
    return keys[1].empty() ? keys[0] : keys[0] + " / " + keys[1];
}

void options::Step(const options::Row& row, int step) {
    std::lock_guard lock(app::UiLock());
    StepShown(row.id, step);
}

int options::Slider(const options::Row& row) {
    bool slider = row.kind == options::Row::Value && row.id == kMusicVolume;
    return slider ? int(Get().music_volume) : -1;
}

void options::Slide(const options::Row& row, int percent) {
    std::lock_guard lock(app::UiLock());
    if (Slider(row) < 0) return;
    Get().music_volume = uint32_t(percent);
    Changed(false);
}

bool options::Held() {
    std::lock_guard lock(app::UiLock());
    return g_display_held;
}

void options::Apply() {
    std::lock_guard lock(app::UiLock());
    cod3::Apply();
}

void options::DropHeld() {
    std::lock_guard lock(app::UiLock());
    g_display_held = false;
}

void options::Reset(Page page) {
    std::lock_guard lock(app::UiLock());
    if (page == Page::Controls) return SetDefaultControls();
    if (page == Page::Extended) return SetDefaultExtended();
    g_display_held = false;
    RestoreDefaults();
}

bool MenuOpen() { return g_open.load(std::memory_order_relaxed); }

void ToggleMenu() {
    std::lock_guard lock(app::UiLock());
    g_open = !g_open;
    g_display_held = false;
    g_capture = -1;
    g_reset = Reset::Idle;
    keys::SpendAll();
}

void DrawUi(double) {
    ImGuiIO& io = ImGui::GetIO();
    if (MenuOpen()) io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
    else io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    io.KeyRepeatRate = 0.1f;  // held arrows step ten times a second, ImGui's twenty is too fast for settings
    io.FontGlobalScale = std::max(1.0f, io.DisplaySize.y / 720.0f);
    console::Draw();
    if (!MenuOpen()) return;
    PollCapture();
    DrawPanel();
}

// F10 opens and closes the panel, Escape closes it unless it cancels a bind
bool MenuMessage(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
    // onto the MONITOR setting's monitor first, the host then sizes the window on the monitor it is on
    if (msg == WM_CREATE) {
        UpdateSplashMonitor();
        UpdateWindowMonitor(hwnd);
        return false;
    }
    if (msg == kHostApplyDisplay) {
        UpdateWindowMonitor(hwnd);
        return false;
    }
    // a lone Alt or F10 would open the window menu and stall the window thread
    if (msg == WM_SYSCOMMAND && (wp & 0xFFF0) == SC_KEYMENU) {
        *result = 0;
        return true;
    }
    bool repeat = lp & (1 << 30);  // held down before this message
    bool key_down = (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && !repeat;
    bool closes = wp == VK_ESCAPE && MenuOpen() && g_capture < 0;
    if (!key_down || (wp != VK_F10 && !closes)) return false;
    ToggleMenu();
    *result = 0;
    return true;
}

}  // namespace cod3
