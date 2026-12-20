// What the shared code asks of the multiplayer image: no single player levels, settings pages or sprint meter.
#include "common/cheats.h"
#include "common/options_menu.h"
#include "common/sprint_meter.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(GUEST_ORIG(Game_HudStance));

bool cod3::CanLoadLevel() { return false; }

void cod3::LoadLevel(int) {}

uint32_t cod3::RecompValues(uint32_t) { return 0; }

bool cod3::ValueOpens(uint32_t, int) { return false; }

void cod3::AddAchievementRowIcon(PPCContext&) {}

// its stance widget has a sprint meter of its own
void cod3::DrawStance(PPCContext& ctx, uint8_t* base) { GUEST_ORIG(Game_HudStance)(ctx, base); }

void cod3::ClipQuad(uint32_t) {}
