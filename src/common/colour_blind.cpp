#include "common/colour_blind.h"

#include <algorithm>
#include <cstdint>

#include "common/settings.h"

namespace cod3 {
namespace {

// Machado 2009 at full severity, then Fidaner's daltonize moving what the eye loses into channels it still sees;
// protanopia, deuteranopia, tritanopia
constexpr float kSimulate[3][9] = {
    {0.152286f, 1.052583f, -0.204868f, 0.114503f, 0.786281f, 0.099216f, -0.003882f, -0.048116f, 1.051998f},
    {0.367322f, 0.860646f, -0.227968f, 0.280085f, 0.672501f, 0.047413f, -0.011820f, 0.042940f, 0.968881f},
    {1.255528f, -0.076749f, -0.178779f, -0.078411f, 0.930809f, 0.147602f, 0.004733f, 0.691367f, 0.303900f},
};
constexpr float kShift[3][9] = {
    {0, 0, 0, 0.7f, 1, 0, 0.7f, 0, 1},
    {0, 0, 0, 0.7f, 1, 0, 0.7f, 0, 1},
    {1, 0, 0.7f, 0, 1, 0.7f, 0, 0, 0},
};

}  // namespace

bool ColourBlindMatrix(float m[9]) {
    uint32_t mode = std::min(Get().colour_blind, kColourBlindModes - 1);
    if (!mode) return false;
    const float* sim = kSimulate[mode - 1];
    const float* shift = kShift[mode - 1];
    // identity plus the shifted share of what the simulation takes away
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            float lost = 0;
            for (int k = 0; k < 3; k++) lost += shift[r * 3 + k] * (float(k == c) - sim[k * 3 + c]);
            m[r * 3 + c] = float(r == c) + lost;
        }
    }
    return true;
}

}  // namespace cod3
