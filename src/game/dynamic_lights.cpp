// Number of Dynamic Lights. Of those on screen the nearest for their size stay, as in Call of Duty 2.
#include <algorithm>
#include <vector>

#include "common/settings.h"
#include "xdk/hle.h"

using kernel::R32;

PPC_EXTERN_FUNC(__imp__sub_8214FF10);
PPC_EXTERN_FUNC(__imp__sub_82423BA8);

namespace {

constexpr uint32_t kAddLight = 0x8214FF10;  // (type, light, lists)
constexpr uint32_t kPointLight = 0;
constexpr uint32_t kRange = 36;  // light, its place first

constexpr uint32_t kView = 0x8290E9A4;
constexpr uint32_t kToView = 368;  // matrix, rows of four floats

struct Light {
    uint32_t at;
    uint32_t lists;
    float distance;  // squared, 1 at its range
};
thread_local std::vector<Light>* g_seen = nullptr;  // where they go instead of the scene

float DistanceInRanges(uint32_t light) {
    uint32_t matrix = R32(kView) + kToView;
    float sum = 0;
    for (uint32_t axis = 0; axis < 12; axis += 4) {
        float d = GF(matrix + 48 + axis);
        for (uint32_t i = 0; i < 3; i++) d += GF(light + i * 4) * GF(matrix + i * 16 + axis);
        sum += d * d;
    }
    float range = GF(light + kRange);
    return sum / (range * range);
}

}  // namespace

PPC_FUNC(sub_8214FF10) {
    if (!g_seen) return __imp__sub_8214FF10(ctx, base);
    uint32_t light = uint32_t(ctx.r[4]);
    g_seen->push_back({light, uint32_t(ctx.r[5]), DistanceInRanges(light)});
}

// (lights, seconds): ages them all and adds the ones on screen to the scene
PPC_FUNC(sub_82423BA8) {
    std::vector<Light> seen;
    g_seen = &seen;
    __imp__sub_82423BA8(ctx, base);
    g_seen = nullptr;
    size_t count = std::min<size_t>(seen.size(), cod3::Get().dynamic_lights);
    std::partial_sort(seen.begin(), seen.begin() + count, seen.end(),
                      [](const Light& a, const Light& b) { return a.distance < b.distance; });
    for (size_t i = 0; i < count; i++) kernel::CallGuest(ctx, kAddLight, {kPointLight, seen[i].at, seen[i].lists});
}
