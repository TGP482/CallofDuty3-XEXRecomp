// a float into guest memory, GF's other half
#pragma once
#include <bit>
#include <cstdint>

#include "kernel/kernel.h"

namespace cod3 {

inline void StoreFloat(uint32_t at, float v) { kernel::W32(at, std::bit_cast<uint32_t>(v)); }

}  // namespace cod3
