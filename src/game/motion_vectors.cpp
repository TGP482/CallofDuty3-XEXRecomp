// Motion vectors for TAA and FSR 3. The level is drawn as scenes (8214F770) into the frame's targets: the view weapon's
// ("RenderViewModels"), then the world's, whose last pass draws the post effects. The motion starts at the first of
// the two, takes the world's camera from the second and ends before that last pass
#include <cstdint>
#include <utility>

#include "common/settings.h"
#include "d3d/fsr.h"
#include "d3d/motion.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::R32;

namespace {

// scene, 0x430 bytes
constexpr uint32_t kSceneDepthPass = 0x308;  // run after its opaque lists
constexpr uint32_t kSceneName = 0x428;
constexpr uint32_t kViewWeaponName = 0x8207A154;
constexpr uint32_t kWorldDepthPasses[] = {0x824208D8, 0x824209F0};  // with depth of field and without
constexpr uint32_t kDevice = 0x8290F24C;

bool g_open = false;  // a level's motion begun and not ended yet

bool IsWorld(uint32_t scene) {
    uint32_t pass = R32(scene + kSceneDepthPass);
    return pass == kWorldDepthPasses[0] || pass == kWorldDepthPasses[1];
}

}  // namespace

// r31 the scene, its targets and viewport set and not cleared yet, as FSR 3 draws it into targets of its own
void BeginSceneMotion(PPCContext& ctx, uint8_t*) {
    uint32_t scene = uint32_t(ctx.r[31]);
    bool world = IsWorld(scene);
    bool weapon = R32(scene + kSceneName) == kViewWeaponName;
    bool wanted = cod3::Get().taa || fsr::On();
    if (!wanted || (!world && !weapon)) return;
    uint32_t dev = R32(kDevice);
    if (!std::exchange(g_open, true)) d3d::MotionBegin(dev);
    if (world) d3d::MotionCamera(dev);
}

// r25 the scene, before its last pass
void EndSceneMotion(PPCContext& ctx, uint8_t*) {
    if (!g_open || !IsWorld(uint32_t(ctx.r[25]))) return;
    g_open = false;
    d3d::MotionEnd(R32(kDevice));
}
