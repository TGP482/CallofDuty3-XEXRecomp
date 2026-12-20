// the image this executable runs, and its addresses where the two differ
#pragma once
#include <cstdint>
#include <string_view>

#include "image_symbols.h"

namespace cod3 {

inline constexpr bool kMultiplayer = std::string_view(IMAGE_XEX) == "codmp_xenonf.xex";

// default.xex's value, else codmp_xenonf.xex's
constexpr uint32_t ByImage(uint32_t single, uint32_t multi) { return kMultiplayer ? multi : single; }

}  // namespace cod3
