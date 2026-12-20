#include "common/ssao.h"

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

}  // namespace

bool SsaoView(float view[4]) {
    float fov_x = GF(kCgame + kFovX);
    float fov_y = GF(kCgame + kFovY);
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

}  // namespace cod3
