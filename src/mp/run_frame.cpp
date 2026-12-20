// The game frame, with vehicles and physics where they really are, then drawn between steps (single player's is in
// game/ai_steps.cpp, with its soldiers).
#include "common/think_steps.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(GUEST_ORIG(Game_RunFrame));

// (msec)
PPC_FUNC(GUEST(Game_RunFrame)) {
    cod3::AdvanceClock(int32_t(ctx.r[3]));
    cod3::RestoreVehicles(ctx);
    cod3::RestorePhysics(ctx);
    GUEST_ORIG(Game_RunFrame)(ctx, base);
    // step bones kept before physics draws its wheels, which RestorePhysics puts back after the vehicles' own
    cod3::KeepVehicleBones();
    cod3::ShowPhysics(ctx);
    cod3::ShowVehicles(ctx);
    cod3::ShowRiders(ctx);
}
