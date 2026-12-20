// the image this executable runs: shared code reaches single player's memory only in default.xex
#pragma once
#include <string_view>

#include "image_symbols.h"

namespace cod3 {

inline constexpr bool kMultiplayer = std::string_view(IMAGE_XEX) == "codmp_xenonf.xex";

}  // namespace cod3
