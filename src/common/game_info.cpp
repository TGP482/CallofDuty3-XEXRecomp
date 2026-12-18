#include "app/app.h"
#include "common/aspect.h"
#include "common/colour_blind.h"
#include "common/key_pad.h"
#include "common/keys.h"
#include "common/menu.h"
#include "common/mouse.h"
#include "common/settings.h"
#include "core/input.h"

const app::GameInfo app::kGame = {
    .title = L"Call of Duty 3 - XEX Recomp",
    .short_title = L"Call of Duty 3 - XEX Recomp",
    .name = L"CallofDuty3",
    .log = "cod3",
    .settings = "settings.toml",
    .splash = L"splash",
    .missing = L"Put the game in the assets folder: its disc image (.iso), or default.xex with its folders beside it.",
    .images = {{"default.xex", "CallofDuty3"}},
    .options = {},
    .load = cod3::LoadSettings,
    .save = cod3::SaveSettings,
    .init = nullptr,
    .loaded = nullptr,
    .window = cod3::MouseWindow,
    .message = [](void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
        return cod3::MenuMessage(hwnd, msg, wp, lp, result) || cod3::MouseMessage(hwnd, msg, wp, lp, result);
    },
    .ui = cod3::DrawUi,
    // the game sees no buttons while the panel has the controller
    .pad = [](int port, input::Pad& pad) {
        if (cod3::MenuOpen()) pad = input::Pad{.connected = pad.connected};
        else if (port == input::KeyboardPort()) cod3::MergeKeys(pad);
    },
    // no rumble on keyboard and mouse
    .rumble = [](int port, uint16_t& left, uint16_t& right) {
        if (port != input::KeyboardPort() || !cod3::keys::KbmActive()) return;
        left = 0;
        right = 0;
    },
    // the main menu: black, cream text, its unselected rows, gold lines and button labels
    .compiler_colours = {.background = 0xFF0C0A08,
                         .text = 0xFFAA9D87,
                         .dim = 0xFF807463,
                         .bar_empty = 0xFF483A15,
                         .bar_full = 0xFFAE8E5D,
                         .lit_text = 0xFF0C0A08},
    .frame_aspect = cod3::FrameAspect,
    .frame_colour = cod3::ColourBlindMatrix,
};
