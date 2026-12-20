// The player's field of view in place of cg_fov's 65, and one of its own for the view weapon.
#include <algorithm>
#include <bit>
#include <cmath>

#include "common/aspect.h"
#include "common/image.h"
#include "common/play.h"
#include "common/settings.h"
#include "common/ssao.h"
#include "xdk/hle.h"

using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_ViewFov));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_FrameView));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_SceneView));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_ModelBone));

namespace {

using namespace cod3;

constexpr float kHalfDegToRad = 0.0087266462f;

// a 4:3 screen's width in degrees; battle actions zoom by writing it
constexpr uint32_t kCgFov = ByImage(0x82A11360, 0x82BA2BC0);
constexpr uint32_t kSceneFov = 0x134;    // scene view
constexpr uint32_t kDetailScale = ByImage(0x825CE5F8, 0x825D74E8);  // distances times this pick a model's detail

constexpr uint32_t kViewMs = ByImage(0x82A95240, 0x82BA13E4);  // the frame's, 0 while paused
constexpr float kBlendMs = 500.0f;

// cgame, a struct per client
constexpr uint32_t kCgame = ByImage(0x82A98D90, 0x82C7D490);
constexpr uint32_t kCgameBytes = ByImage(5840, 6368);
constexpr uint32_t kRefdef = ByImage(0, 480);  // multiplayer's cgame has more before its view
constexpr uint32_t kFovX = 4464 + kRefdef;  // the view's, in degrees
constexpr uint32_t kViewOrigin = 4480 + kRefdef;
constexpr uint32_t kViewLeft = 4508 + kRefdef;
constexpr uint32_t kViewUp = 4520 + kRefdef;

// model instances by handle: an index, its serial above it
constexpr uint32_t kModels = ByImage(0x82A45ED8, 0x82BEA1C8);  // a pointer and its serial each
constexpr uint32_t kModelIndexBits = 14;
constexpr uint32_t kMaxModels = 4096;
constexpr uint32_t kModelEntity = 0xB0;  // null for the view weapon's

bool g_fov_set = false;    // cg_fov holds the player's
float g_cutscene = 0.0f;   // 0 in play, 1 in a cutscene, between the two while one turns into the other
float g_gun_scale = 1.0f;  // how much larger the view weapon is drawn than the world's fov would

void StoreFloat(uint32_t at, float v) { W32(at, std::bit_cast<uint32_t>(v)); }

// a struggle frames its shot as a cutscene does; the grenade throw back looks as in play
bool ConsoleView() { return InCutscene() || (InBattleAction() && !ReturningGrenade()); }

void StepBlend() {
    float step = float(R32(kViewMs)) / kBlendMs;
    g_cutscene = std::clamp(g_cutscene + (ConsoleView() ? step : -step), 0.0f, 1.0f);
}

// cutscenes and struggles keep the console's view, they show what is past its edges
float Blended(int setting) {
    float eased = g_cutscene * g_cutscene * (3.0f - 2.0f * g_cutscene);
    return std::lerp(float(setting), float(kStockFov), eased);
}

float WorldFov() { return Blended(Get().field_of_view); }
float GunFov() { return Blended(Get().viewmodel_field_of_view); }

float HalfTan(float fov) { return std::tan(fov * kHalfDegToRad); }

float FromHalfTan(float tangent) { return std::atan(tangent) / kHalfDegToRad; }

// the setting with a battle action's zoom on top
float Zoomed(float setting, float cg_fov) {
    // the look speed divides by cg_fov less 20
    if (cg_fov == float(kStockFov)) return std::max(setting, 20.01f);
    return FromHalfTan(HalfTan(setting) * HalfTan(cg_fov) / HalfTan(float(kStockFov)));
}

// the view's fov with the aim's zoom, which is in degrees and must not zoom out of a narrow view
float ViewFov(float setting, PPCContext& ctx, uint8_t* base) {
    GUEST_ORIG(Game_ViewFov)(ctx, base);
    if (setting < kStockFov) ctx.f[1] = std::min(ctx.f[1], double(GF(kCgFov)));
    return float(ctx.f[1]);
}

// cg_fov reads as the setting while this lives
struct FovScope {
    float stock = GF(kCgFov);

    explicit FovScope(float setting) {
        StoreFloat(kCgFov, Zoomed(setting, stock));
        g_fov_set = true;
    }
    ~FovScope() {
        g_fov_set = false;
        StoreFloat(kCgFov, stock);
    }
};

float ViewFovWith(float setting, PPCContext& ctx, uint8_t* base) {
    FovScope scope(setting);
    return ViewFov(setting, ctx, base);
}

// the view weapon's model, which follows the view and no entity
bool IsViewWeapon(uint32_t handle) {
    uint32_t index = handle & ((1u << kModelIndexBits) - 1);
    if (index >= kMaxModels) return false;
    uint32_t entry = kModels + index * 8;
    uint32_t model = R32(entry);
    return model && R32(entry + 4) == handle >> kModelIndexBits && !R32(model + kModelEntity);
}

// sideways and up from the eye, as the view weapon is drawn
void MoveWithGun(uint32_t origin) {
    uint32_t view = kCgame + ClientIndex() * kCgameBytes;
    float offset[3];
    for (uint32_t i = 0; i < 3; i++) offset[i] = GF(origin + i * 4) - GF(view + kViewOrigin + i * 4);
    for (uint32_t axis : {view + kViewLeft, view + kViewUp}) {
        float along = 0;
        for (uint32_t i = 0; i < 3; i++) along += offset[i] * GF(axis + i * 4);
        along *= g_gun_scale - 1.0f;
        for (uint32_t i = 0; i < 3; i++) StoreFloat(origin + i * 4, GF(origin + i * 4) + along * GF(axis + i * 4));
    }
}

}  // namespace

// the view's fov in f1
PPC_FUNC(GUEST(Game_ViewFov)) {
    float setting = WorldFov();
    if (g_fov_set) ViewFov(setting, ctx, base);
    else ViewFovWith(setting, ctx, base);
}

// the frame's fov, look speed and model detail, all from cg_fov
PPC_FUNC(GUEST(Game_FrameView)) {
    StepBlend();
    float gun = ViewFovWith(GunFov(), ctx, base);
    float setting = WorldFov();
    FovScope scope(setting);
    g_gun_scale = HalfTan(ViewFov(setting, ctx, base)) / HalfTan(gun);
    GUEST_ORIG(Game_FrameView)(ctx, base);
    StoreFloat(kDetailScale, GF(kDetailScale) / float(Get().draw_distance));
    // the frame's shape shows more or less at the sides, the height stays
    uint32_t fov_x = kCgame + ClientIndex() * kCgameBytes + kFovX;
    float wider = FrameAspect() / GameAspect();
    StoreFloat(fov_x, FromHalfTan(HalfTan(GF(fov_x)) * wider));
    if (ClientIndex() == 0) LatchSsaoView();
}

// (scene view): draws the view weapon, a scene of its own
PPC_FUNC(GUEST(Game_SceneView)) {
    uint32_t fov = uint32_t(ctx.r[3]) + kSceneFov;
    float world = GF(fov);
    StoreFloat(fov, FromHalfTan(HalfTan(world) / g_gun_scale));
    GUEST_ORIG(Game_SceneView)(ctx, base);
    StoreFloat(fov, world);
}

// (model, bone, out origin and axes): what an effect follows; a muzzle flash is drawn in the world, not with its gun
PPC_FUNC(GUEST(Game_ModelBone)) {
    uint32_t model = uint32_t(ctx.r[3]);
    uint32_t origin = uint32_t(ctx.r[5]);
    GUEST_ORIG(Game_ModelBone)(ctx, base);
    if (uint8_t(ctx.r[3]) && g_gun_scale != 1.0f && IsViewWeapon(model)) MoveWithGun(origin);
}
