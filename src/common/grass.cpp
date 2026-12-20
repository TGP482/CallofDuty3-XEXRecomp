// Grass. Off, the fields of blades are not drawn; tufts placed as models stay. Farther with the draw distance.
#include <algorithm>
#include <bit>

#include "common/image.h"
#include "common/settings.h"
#include "xdk/hle.h"

using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_QueueGrass));

namespace {

using cod3::ByImage;

// what a level's script sets
constexpr uint32_t kPatches = ByImage(0x825CC590, 0x825D5414);   // most drawn, the nearest kept
constexpr uint32_t kThinFrom = ByImage(0x825CC594, 0x825D5418);  // blades thin out past this
constexpr uint32_t kFadeTo = ByImage(0x825CC59C, 0x825D5440);    // and are gone past this
constexpr uint32_t kMaxPatches = 2048;      // the pool's

// the blades' shader fades them by grass_fadeout, set from kFadeTo only as the level loads
constexpr uint32_t kFadeOut = 184;      // grass manager, the constant
constexpr uint32_t kConstantData = 20;
constexpr float kFadeCurve = 0.33f;

bool g_fade_scaled = false;

void StoreFloat(uint32_t at, float v) { W32(at, std::bit_cast<uint32_t>(v)); }

void UpdateFadeOut(uint32_t grass, float fade) {
    uint32_t constant = R32(R32(grass) + kFadeOut);
    if (!constant) return;
    uint32_t data = R32(constant + kConstantData);
    StoreFloat(data, 1.0f / (kFadeCurve * fade * fade));
    StoreFloat(data + 4, fade);
}

// the distances and patch count times the setting while this lives
struct FartherGrass {
    uint32_t patches = R32(kPatches);
    float thin_from = GF(kThinFrom);
    float fade_to = GF(kFadeTo);

    explicit FartherGrass(float scale) {
        W32(kPatches, std::min(uint32_t(float(patches) * scale * scale), kMaxPatches));
        StoreFloat(kThinFrom, thin_from * scale);
        StoreFloat(kFadeTo, fade_to * scale);
    }
    ~FartherGrass() {
        W32(kPatches, patches);
        StoreFloat(kThinFrom, thin_from);
        StoreFloat(kFadeTo, fade_to);
    }
};

}  // namespace

// (grass): queues the frame's grass draws
PPC_FUNC(GUEST(Game_QueueGrass)) {
    if (!cod3::Get().grass) return;
    float scale = float(cod3::Get().draw_distance);
    uint32_t grass = uint32_t(ctx.r[3]);
    if (scale != 1 || g_fade_scaled) UpdateFadeOut(grass, GF(kFadeTo) * scale);
    g_fade_scaled = scale != 1;
    FartherGrass farther(scale);
    GUEST_ORIG(Game_QueueGrass)(ctx, base);
}
