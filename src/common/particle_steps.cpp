// Particles step every frame. The console steps an emitter only once an interval for its distance has passed: 1/30 of
// a second on screen, 1/60 to 1/10 off it, so smoke and fire moved at 30 fps or less however fast the game ran.
#include "xdk/hle.h"

// (table, distance): the interval an emitter on screen waits between steps
PPC_FUNC(GUEST(Game_EmitterInterval)) { ctx.f[1] = 0.0; }

// (distance, index out): the interval for an emitter off screen or after a long frame
PPC_FUNC(GUEST(Game_EmitterIntervalFar)) { ctx.f[1] = 0.0; }
