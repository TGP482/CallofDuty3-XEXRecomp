#include "common/ssao.h"

#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>

#include "common/image.h"
#include "xdk/hle.h"

namespace cod3 {
namespace {

constexpr float kHalfDegToRad = 0.0087266462f;

// the first client's view, in degrees, wider for ultrawide
constexpr uint32_t kCgame = ByImage(0x82A98D90, 0x82C7D490);
constexpr uint32_t kFovX = ByImage(4464, 4944);
constexpr uint32_t kFovY = kFovX + 4;

// r_znear and the far plane the scene's projection takes (824208D8)
constexpr uint32_t kZNearDvar = ByImage(0x82A11C84, 0x82BA3464);
constexpr uint32_t kDvarValue = 0x1C;
constexpr uint32_t kZFar = ByImage(0x825CDA6C, 0x825D68B8);

bool Sane(float fov) { return fov > 1.0f && fov < 179.0f; }

// the game zeroes its view before each frame's camera work, so the render thread reads this copy
std::atomic<uint64_t> g_fov{0};  // float bits, x low and y high

}  // namespace

bool SsaoView(float view[4]) {
    uint64_t fov = g_fov;
    float fov_x = std::bit_cast<float>(uint32_t(fov));
    float fov_y = std::bit_cast<float>(uint32_t(fov >> 32));
    uint32_t dvar = kernel::R32(kZNearDvar);
    if (!Sane(fov_x) || !Sane(fov_y) || !dvar) return false;
    float znear = GF(dvar + kDvarValue);
    float zfar = GF(kZFar);
    if (!(znear > 0.0f) || !(zfar > znear)) return false;
    view[0] = std::tan(fov_x * kHalfDegToRad);
    view[1] = std::tan(fov_y * kHalfDegToRad);
    view[2] = znear;
    view[3] = zfar;
    return true;
}

void LatchSsaoView() {
    uint64_t fov_x = kernel::R32(kCgame + kFovX);
    uint64_t fov_y = kernel::R32(kCgame + kFovY);
    g_fov = fov_y << 32 | fov_x;
}

}  // namespace cod3
