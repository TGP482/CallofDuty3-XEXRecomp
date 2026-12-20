// The draw distance option: world meshes, trees and the far plane; fov.cpp scales the models' detail, grass.cpp the grass.
#include <bit>

#include "common/image.h"
#include "common/settings.h"
#include "xdk/hle.h"

using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_MeshDetail));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_DrawScene));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_EntityFrustum));

namespace {

using cod3::ByImage;

// Mesh: simpler ones, each with the distance it starts at
constexpr uint32_t kDetailCount = 20;
constexpr uint32_t kDetails = 24;
constexpr uint32_t kDetailBytes = 8;
constexpr uint32_t kFixedDetail = 0x80;  // the caller picks

constexpr uint32_t kView = ByImage(0x8290E9A4, 0x82A8C12C);
constexpr uint32_t kToView = 368;  // matrix, rows of four floats

// SpeedTree's tree: its detail goes from full at the near distance to least at the far one
constexpr uint32_t kTreeFar = 64;
constexpr uint32_t kTreeNear = 68;

constexpr uint32_t kZFar = ByImage(0x82A11B2C, 0x82BA330C);  // dvar pointer, r_zfar
constexpr uint32_t kDvarFloat = 0x1C;
constexpr uint32_t kLevelFar = ByImage(0x82AA56E8, 0x82C91F98);  // a level's own, the larger of the two culls

bool g_far_set = false;  // the far plane reads as the setting's

float Scale() { return float(cod3::Get().draw_distance); }

float Depth(uint32_t point) {
    uint32_t row = R32(kView) + kToView + 8;
    return GF(point) * GF(row) + GF(point + 4) * GF(row + 16) + GF(point + 8) * GF(row + 32) + GF(row + 48);
}

void StoreFloat(uint32_t at, float v) { W32(at, std::bit_cast<uint32_t>(v)); }

// a guest float times the setting while this lives
struct Scaled {
    uint32_t at;
    float stock = GF(at);

    explicit Scaled(uint32_t at) : at(at) { StoreFloat(at, stock * Scale()); }
    ~Scaled() { StoreFloat(at, stock); }
};

// the scene and the frustum that culls entities both end at the far plane; the frustum is built inside the scene
void WithFar(PPCFunc* call, PPCContext& ctx, uint8_t* base) {
    if (g_far_set) return call(ctx, base);
    Scaled zfar(R32(kZFar) + kDvarFloat);
    Scaled level(kLevelFar);
    g_far_set = true;
    call(ctx, base);
    g_far_set = false;
}

}  // namespace

// (mesh, flags, _, centre): the mesh to draw that far away
PPC_FUNC(GUEST(Game_MeshDetail)) {
    float scale = Scale();
    if (scale == 1 || uint32_t(ctx.r[4]) & kFixedDetail) return GUEST_ORIG(Game_MeshDetail)(ctx, base);
    uint32_t mesh = uint32_t(ctx.r[3]);
    float depth = Depth(uint32_t(ctx.r[6])) / scale;
    uint32_t details = R32(mesh + kDetails);
    for (uint32_t i = R32(mesh + kDetailCount); i-- > 0;) {
        uint32_t detail = details + i * kDetailBytes;
        if (depth <= GF(detail + 4)) continue;
        if (uint32_t simpler = R32(detail)) ctx.r[3] = simpler;
        return;
    }
}

#if HAS_Game_TreeDetail
PPC_EXTERN_FUNC(GUEST_ORIG(Game_TreeDetail));

// (tree): its detail from the camera's distance, in f1; single player's
PPC_FUNC(GUEST(Game_TreeDetail)) {
    uint32_t tree = uint32_t(ctx.r[3]);
    Scaled near_detail(tree + kTreeNear);
    Scaled far_detail(tree + kTreeFar);
    GUEST_ORIG(Game_TreeDetail)(ctx, base);
}
#endif

// (view): draws the frame's scene
PPC_FUNC(GUEST(Game_DrawScene)) { WithFar(GUEST_ORIG(Game_DrawScene), ctx, base); }

// builds the frustum that culls entities
PPC_FUNC(GUEST(Game_EntityFrustum)) { WithFar(GUEST_ORIG(Game_EntityFrustum), ctx, base); }
