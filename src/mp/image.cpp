// What the shared code asks of the multiplayer image: no single player levels, achievements or sprint meter.
#include "common/achievement_sync.h"
#include "common/cheats.h"
#include "common/sprint_meter.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(GUEST_ORIG(Game_HudStance));

bool cod3::CanLoadLevel() { return false; }

void cod3::LoadLevel(int) {}

void cod3::ForgetAwardedAchievements() {}

// its stance widget has a sprint meter of its own
void cod3::DrawStance(PPCContext& ctx, uint8_t* base) { GUEST_ORIG(Game_HudStance)(ctx, base); }

void cod3::ClipQuad(uint32_t) {}
