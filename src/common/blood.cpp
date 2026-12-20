// Show Blood. Off, hits on flesh only throw up dust, as in Call of Duty 2.
#include <cstring>

#include "common/image.h"
#include "common/settings.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(GUEST_ORIG(Game_StartEffect));

namespace {

using cod3::ByImage;

constexpr uint32_t kFindEffect = ByImage(0x824293E8, 0x824402C8);  // (name)
constexpr uint32_t kEffectName = 116;

constexpr char kFlesh[] = "flesh";  // in the name of every effect with blood
constexpr char kDustOnly[] = "bullet_smg_fleshdustonly";  // in every level

bool OnFlesh(uint32_t effect) {
    auto* name = static_cast<const char*>(kernel::HostPtr(effect + kEffectName));
    return std::strstr(name, kFlesh) != nullptr;
}

uint32_t DustOnly(PPCContext& ctx) {
    static const uint32_t name = [] {
        uint32_t at = mem::AllocSystem(sizeof(kDustOnly));
        std::memcpy(kernel::HostPtr(at), kDustOnly, sizeof(kDustOnly));
        return at;
    }();
    return uint32_t(kernel::CallGuest(ctx, kFindEffect, {name}));
}

}  // namespace

// (owner, effect, place, ...): starts a particle effect, none for effect 0
PPC_FUNC(GUEST(Game_StartEffect)) {
    uint32_t effect = uint32_t(ctx.r[4]);
    if (effect && !cod3::Get().show_blood && OnFlesh(effect)) ctx.r[4] = DustOnly(ctx);
    GUEST_ORIG(Game_StartEffect)(ctx, base);
}
