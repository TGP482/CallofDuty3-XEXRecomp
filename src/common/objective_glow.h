// the pulsing gold of objective items, a tint their materials add to the lit colour
#pragma once
#include <cstdint>

namespace cod3 {

inline constexpr uint32_t kNoConstant = ~0u;

// before a material sends its constants
void NoteMaterial(uint32_t effect, uint32_t material);

// (stage table): with the glow off, the constant of the noted material's tint, to be sent as 0
uint32_t HiddenTint(uint32_t stage);

}  // namespace cod3
