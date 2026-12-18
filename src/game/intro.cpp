// Skips the movies before the title screen: the legal screen, the logos and the attract movie, which still plays when
// the title screen is left alone. Any movie can be skipped with Escape or Start.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "common/keys.h"
#include "common/settings.h"
#include "core/input.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(__imp__sub_824EF308);
PPC_EXTERN_FUNC(__imp__sub_824EF788);
PPC_EXTERN_FUNC(__imp__sub_821269B8);
PPC_EXTERN_FUNC(__imp__sub_821262B8);
PPC_EXTERN_FUNC(sub_82126628);

namespace {

constexpr uint32_t kMoviesDue = 0x119;  // a byte of the main menu's
constexpr uint32_t kFinale = 0x8206FB48;  // the ending's name, played here too once the game is finished

bool g_movies_due = false;
uint32_t g_player = 0;
bool g_skip_held = true;

bool SkipHeld() {
    bool start = input::HeldOnAnyControllerPad().buttons & input::kStart;
    return start || cod3::keys::Down(VK_ESCAPE);
}

// a press still held from before the movie does not count
bool SkipPressed(uint32_t player) {
    bool held = SkipHeld();
    bool pressed = held && !g_skip_held && player == g_player;
    g_player = player;
    g_skip_held = held;
    return pressed;
}

}  // namespace

// (main menu): its frame, the movies run inside the first one
PPC_FUNC(sub_824EF788) {
    g_movies_due = kernel::R8(uint32_t(ctx.r[3]) + kMoviesDue) != 0;
    __imp__sub_824EF788(ctx, base);
    g_movies_due = false;
}

// (name, folder): plays a movie to its end
PPC_FUNC(sub_824EF308) {
    bool intro = g_movies_due && uint32_t(ctx.r[3]) != kFinale;
    if (intro && cod3::Get().skip_intros) return;
    __imp__sub_824EF308(ctx, base);
}

// (player): true once its movie has ended, polled every frame by the blocking movie loops
PPC_FUNC(sub_821269B8) {
    if (!SkipPressed(uint32_t(ctx.r[3]))) {
        __imp__sub_821269B8(ctx, base);
        return;
    }
    sub_82126628(ctx, base);
    ctx.r[3] = 1;
}

// (player): its frame; a level's opening movie runs on it alone while the level loads
PPC_FUNC(sub_821262B8) {
    if (SkipPressed(uint32_t(ctx.r[3]))) {
        uint32_t player = uint32_t(ctx.r[3]);
        sub_82126628(ctx, base);
        ctx.r[3] = player;
    }
    __imp__sub_821262B8(ctx, base);
}
