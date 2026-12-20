#include "common/objective_glow.h"

#include "common/settings.h"
#include "xdk/hle.h"

using kernel::R32;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_GlowMaterial1));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_GlowMaterial2));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_GlowMaterial3));

namespace {

using namespace cod3;

// effect
constexpr uint32_t kParamCount = 16;
constexpr uint32_t kParams = 20;
constexpr uint32_t kParamBytes = 36;  // its name's record first, which starts with the name's hash
constexpr uint32_t kTint = 0x0041693F;
constexpr uint32_t kPulseRate = 0x343E8C14;  // only objective materials have one

// material: what its two pixel shaders read, then the prepared tables of the same
constexpr uint32_t kPixelInputs = 176;
constexpr uint32_t kOtherPixelInputs = 192;
constexpr uint32_t kTables = 220;
constexpr uint32_t kPixelTable = 192;
constexpr uint32_t kOtherPixelTable = 256;

// inputs
constexpr uint32_t kInputCount = 8;
constexpr uint32_t kInputs = 12;
constexpr uint32_t kInputBytes = 24;
constexpr uint32_t kInputParam = 0;
constexpr uint32_t kInputRegister = 4;
constexpr uint32_t kInputKind = 8;
constexpr uint32_t kFloats = 0;

constexpr uint32_t kFirstPixelConstant = 256;

uint32_t g_material = 0;  // an objective one with its glow hidden
uint32_t g_tint = 0;

// its place in the effect's list
uint32_t FindParam(uint32_t effect, uint32_t hash) {
    uint32_t count = R32(effect + kParamCount);
    uint32_t param = R32(effect + kParams);
    for (uint32_t i = 0; i < count; i++, param += kParamBytes) {
        uint32_t name = R32(param);
        if (name && R32(name) == hash) return i;
    }
    return kNoConstant;
}

}  // namespace

namespace cod3 {

void NoteMaterial(uint32_t effect, uint32_t material) {
    g_material = 0;
    if (Get().objective_glow || FindParam(effect, kPulseRate) == kNoConstant) return;
    g_tint = FindParam(effect, kTint);
    g_material = material;
}

uint32_t HiddenTint(uint32_t stage) {
    if (!g_material) return kNoConstant;
    uint32_t tables = R32(g_material + kTables);
    uint32_t inputs = 0;
    if (stage == tables + kPixelTable) inputs = g_material + kPixelInputs;
    else if (stage == tables + kOtherPixelTable) inputs = g_material + kOtherPixelInputs;
    else return kNoConstant;
    uint32_t count = R32(inputs + kInputCount);
    uint32_t input = R32(inputs + kInputs);
    for (uint32_t i = 0; i < count; i++, input += kInputBytes) {
        if (R32(input + kInputKind) == kFloats && R32(input + kInputParam) == g_tint)
            return kFirstPixelConstant + R32(input + kInputRegister);
    }
    return kNoConstant;
}

}  // namespace cod3

// (effect, material): the next objects and the other passes; 821563A8, the first object, is in materials.cpp
PPC_FUNC(GUEST(Game_GlowMaterial1)) {
    NoteMaterial(uint32_t(ctx.r[3]), uint32_t(ctx.r[4]));
    GUEST_ORIG(Game_GlowMaterial1)(ctx, base);
}

PPC_FUNC(GUEST(Game_GlowMaterial2)) {
    NoteMaterial(uint32_t(ctx.r[3]), uint32_t(ctx.r[4]));
    GUEST_ORIG(Game_GlowMaterial2)(ctx, base);
}

PPC_FUNC(GUEST(Game_GlowMaterial3)) {
    NoteMaterial(uint32_t(ctx.r[3]), uint32_t(ctx.r[4]));
    GUEST_ORIG(Game_GlowMaterial3)(ctx, base);
}
