#include "app/app.h"
#include "common/menu.h"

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
    .load = nullptr,
    .save = nullptr,
    .init = nullptr,
    .loaded = nullptr,
    .window = nullptr,
    .message = cod3::MenuMessage,
    .ui = cod3::DrawUi,
    .pad = cod3::MenuPad,
    .rumble = nullptr,
    // the main menu: black, cream text, its unselected rows, gold lines and button labels
    .compiler_colours = {.background = 0xFF0C0A08,
                         .text = 0xFFAA9D87,
                         .dim = 0xFF807463,
                         .bar_empty = 0xFF483A15,
                         .bar_full = 0xFFAE8E5D,
                         .lit_text = 0xFF0C0A08},
};
