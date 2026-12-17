// The FPS counter, in the game's own font at the top left of every screen.
#include <chrono>
#include <cstdio>

#include "common/settings.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::CallGuest;

PPC_EXTERN_FUNC(__imp__sub_8212DED0);

namespace {

constexpr uint32_t kGameFont = 0x824CEB20;
constexpr uint32_t kAddString = 0x82134F70;  // (font, text, x, y, z, colour, x scale, y scale)
constexpr uint32_t kFontHeight = 28;

// on the game's 640x480 screen
constexpr double kSize = 15;
constexpr double kMargin = 8;
constexpr double kFront = -9999;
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

void AddText(PPCContext& ctx, uint32_t font, uint32_t text, double at, double z, uint32_t colour) {
    double scale = kSize / kernel::R32(font + kFontHeight);
    ctx.f[1] = at;
    ctx.f[2] = at;
    ctx.f[3] = z;
    ctx.f[4] = scale;
    ctx.f[5] = scale;
    // a float uses up an integer register too
    CallGuest(ctx, kAddString, {font, text, 0, 0, 0, colour});
}

void DrawFps(PPCContext& ctx, double fps) {
    uint32_t font = uint32_t(CallGuest(ctx, kGameFont, {}));
    if (!font || !kernel::R32(font + kFontHeight)) return;
    static uint32_t text = mem::AllocSystem(kMaxText);
    if (!text) return;
    std::snprintf(static_cast<char*>(kernel::HostPtr(text)), kMaxText, "FPS: %.1f", fps);
    AddText(ctx, font, text, kMargin + 1, kFront + 1, 0xFF000000);
    AddText(ctx, font, text, kMargin, kFront, 0xFFFFFFFF);
}

}  // namespace

// nglPresent: sorts the frame's text by z, then sends it
PPC_FUNC(sub_8212DED0) {
    double fps = CountFrame();
    if (cod3::Get().fps_counter) DrawFps(ctx, fps);
    __imp__sub_8212DED0(ctx, base);
}
