#include "app/app.h"
#include "app/panel.h"
#include "common/aspect.h"
#include "common/image.h"
#include "common/key_pad.h"
#include "common/keys.h"
#include "common/menu.h"
#include "common/menu_font.h"
#include "common/mouse.h"
#include "common/settings.h"
#include "common/win32.h"
#include "core/diag.h"
#include "core/input.h"

const app::GameInfo app::kGame = {
    .title = L"Call of Duty 3 - XEX Recomp",
    .short_title = L"Call of Duty 3 - XEX Recomp",
    .name = L"CallofDuty3",
    .log = "cod3",
    .settings = "settings.toml",
    .splash = L"splash",
    .missing = L"Put the game in the assets folder: its disc image (.iso), or default.xex, codmp_xenonf.xex and their folders.",
    .images = {{"default.xex", "CoD3"}, {"codmp_xenonf.xex", "CoD3mp"}},
    // French first, the language the game falls back to without the console's (82458798)
    .releases = {{"default.xex", "6f9247bb74c4006632a8556dcd1d41332139ff83", nullptr, L"Call of Duty 3 (Europe)",
                  nullptr, {app::kFrench, app::kItalian, app::kSpanish}},
                 {"codmp_xenonf.xex", "758c31d57488502bdef19b5c016a97adfd81c28a", "mp_eu.toml",
                  L"Call of Duty 3 (Europe)", nullptr, {app::kFrench, app::kItalian, app::kSpanish}}},
    .options = {},
    .load = cod3::LoadSettings,
    .save = cod3::SaveSettings,
    .init = cod3::SetUpMenu,
    .loaded = nullptr,
    .window = cod3::MouseWindow,
    .message = [](void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
        // F3's frame capture and thread dump are for debug builds
        if (!diag::kDebug && msg == WM_KEYDOWN && wp == VK_F3) {
            *result = 0;
            return true;
        }
        return cod3::MenuMessage(hwnd, msg, wp, lp, result) || cod3::MouseMessage(hwnd, msg, wp, lp, result);
    },
    .ui = cod3::DrawUi,
    // the panel first: it holds Start back for a moment to see if Back follows, the keyboard's must not wait
    .pad = [](int port, input::Pad& pad) {
        app::panel::Pad(port, pad);
        if (port == input::KeyboardPort() && !cod3::MenuOpen()) cod3::MergeKeys(pad);
    },
    .rumble = cod3::Rumble,
    .talk_key = cod3::kMultiplayer ? +[] { return cod3::keys::Held(cod3::keys::kTalk); } : nullptr,
    .achievements = app::panel::ShowAchievements,
    .live = cod3::kMultiplayer ? app::panel::OpenDashboard : nullptr,
    .picture_font = cod3::MenuFont,
    // the main menu: black, cream text, its unselected rows, gold lines and button labels
    .compiler_colours = {.background = 0xFF0C0A08,
                         .text = 0xFFAA9D87,
                         .dim = 0xFF807463,
                         .bar_empty = 0xFF483A15,
                         .bar_full = 0xFFAE8E5D,
                         .lit_text = 0xFF0C0A08},
    .languages = {app::kEnglish},
    .frame_aspect = cod3::FrameAspect,
    .keyboard = true,
};
