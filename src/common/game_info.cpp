#include "app/app.h"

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
    .message = nullptr,
    .ui = nullptr,
    .pad = nullptr,
    .rumble = nullptr,
    .compiler_colours = {},
};
