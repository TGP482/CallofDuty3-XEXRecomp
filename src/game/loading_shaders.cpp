// A level's loading screen stays up until the listed shaders and pipelines whose shaders it created are built, the
// game's own loading frame drawn meanwhile with "COMPILING SHADERS: N%"; off, shaders build async when first drawn.
#include <chrono>
#include <cstdio>
#include <thread>

#include "common/game_text.h"
#include "common/settings.h"
#include "d3d/shader_list.h"
#include "gpu/compiler.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::CallGuest;

PPC_EXTERN_FUNC(__imp__sub_82517A00);
PPC_EXTERN_FUNC(__imp__sub_825228E8);

namespace {

constexpr uint32_t kLoadingFrame = 0x82525308;  // (present) the spinning icon, as the load draws it between steps
constexpr uint32_t kBoostMs = 250;  // outlasts a frame, so the boost ends soon after the hold
constexpr auto kFrameTime = std::chrono::milliseconds(16);
constexpr double kTextSize = 15;  // AddGameText's
constexpr double kScreenWidth = 640;
constexpr double kTextTop = 440;
constexpr size_t kTextBytes = 32;

int g_percent = -1;  // while holding

// single player keeps the lists; multiplayer's shaders stay out of them
[[maybe_unused]] const bool g_recorded = (gpu::RecordLists(), true);

void DrawPercent(PPCContext& ctx) {
    static const uint32_t text = mem::AllocSystem(kTextBytes);
    char* out = static_cast<char*>(kernel::HostPtr(text));
    std::snprintf(out, kTextBytes, "COMPILING SHADERS: %d%%", g_percent);
    double width = cod3::GameTextWidth(ctx, text, kTextSize);
    cod3::AddGameText(ctx, text, (kScreenWidth - width) / 2, kTextTop);
}

}  // namespace

// (map, saved game): loads the level; the hold starts once it is loaded and ends when what it queued is built
PPC_FUNC(sub_82517A00) {
    bool hold = cod3::Get().loading_shaders;
    uint32_t before = gpu::Listed().done;
    if (hold) gpu::StartListed();
    __imp__sub_82517A00(ctx, base);
    for (gpu::ListedProgress p = gpu::Listed(); hold && p.done < p.queued; p = gpu::Listed()) {
        g_percent = int((p.done - before) * 100 / (p.queued - before));
        gpu::BoostBuilds(kBoostMs);
        CallGuest(ctx, kLoadingFrame, {1});
        std::this_thread::sleep_for(kFrameTime);
    }
    g_percent = -1;
}

// the loading frame's icon
PPC_FUNC(sub_825228E8) {
    __imp__sub_825228E8(ctx, base);
    if (g_percent >= 0) DrawPercent(ctx);
}
