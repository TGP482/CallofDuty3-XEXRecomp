// The FPS counter, in the game's own font at the top left of every screen.
#include <chrono>
#include <cstdio>

#include "common/achievement_popup.h"
#include "common/aspect.h"
#include "common/game_text.h"
#include "common/play.h"
#include "common/settings.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(GUEST_ORIG(Game_Present));

namespace {

constexpr uint32_t kMaxText = 32;

// averaged over half a second
double CountFrame() {
    using Clock = std::chrono::steady_clock;
    static Clock::time_point start = Clock::now();
    static int frames = 0;
    static double fps = 0;
    frames++;
    double elapsed = std::chrono::duration<double>(Clock::now() - start).count();
    if (elapsed >= 0.5) {
        fps = frames / elapsed;
        frames = 0;
        start = Clock::now();
    }
    return fps;
}

void DrawFps(PPCContext& ctx, double fps) {
    static uint32_t text = mem::AllocSystem(kMaxText);
    if (!text) return;
    std::snprintf(static_cast<char*>(kernel::HostPtr(text)), kMaxText, "FPS: %.1f", fps);
    cod3::AddGameText(ctx, text, cod3::kTextMargin, cod3::kTextMargin);
}

}  // namespace

// nglPresent: sorts the frame's text by z, then sends it
PPC_FUNC(GUEST(Game_Present)) {
    double fps = CountFrame();
    cod3::FitLevel(cod3::InLevel());
    if (cod3::Get().fps_counter) DrawFps(ctx, fps);
    cod3::DrawAchievementPopup(ctx);
    cod3::FitLevel(false);
    GUEST_ORIG(Game_Present)(ctx, base);
}
