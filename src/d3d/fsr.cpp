#include "d3d/fsr.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <d3d12.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <mutex>
#include <utility>

#include <api/include/dx12/ffx_api_dx12.h>
#include <upscalers/include/ffx_upscale.h>

#include "app/app.h"
#include "common/image.h"
#include "common/settings.h"
#include "core/log.h"
#include "d3d/fsr/vulkan.h"
#include "d3d/shader_list.h"
#include "d3d/taa.h"
#include "gpu/compiler.h"

namespace fsr {

namespace {

constexpr uint32_t kMinPercent = 33;
constexpr uint32_t kMaxPercent = 100;
constexpr uint32_t kBuildSize = 256;  // of the context made only to build the shaders, which no size changes
constexpr float kMetersPerUnit = 0.0254f;  // the game measures in inches

enum class Status { NotSupported, MissingFiles, Ready };
std::atomic<Status> g_status{Status::NotSupported};

std::mutex g_lock;  // the contexts and the device they are made on
ID3D12Device* g_device = nullptr;
bool g_vulkan = false;  // the contexts are made on Vulkan's device
ffxContext g_upscale = nullptr;
uint32_t g_upscale_w = 0;  // the output size it was made for
uint32_t g_upscale_h = 0;
std::chrono::steady_clock::time_point g_last{};  // the last Upscale

// the first errors and warnings only: one that repeats each frame would flood the log
void Message(uint32_t type, const wchar_t* msg) {
    constexpr int kMaxMessages = 32;
    static std::atomic<int> count{0};
    if (count++ >= kMaxMessages) return;
    if (type == FFX_API_MESSAGE_TYPE_ERROR) LOGE("FSR: %ls", msg);
    else LOGR("FSR: %ls", msg);
}

// whether this device runs the upscaler: the API names its versions for it
bool Available() {
    ffxQueryDescGetVersions q{};
    q.header.type = FFX_API_QUERY_DESC_TYPE_GET_VERSIONS;
    q.createDescType = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
    q.device = g_vulkan ? vulkan::Device() : g_device;
    uint64_t count = 0;
    q.outputCount = &count;
    return ffxQuery(nullptr, &q.header) == FFX_API_RETURN_OK && count;
}

void Destroy(ffxContext& ctx) {
    if (ctx) ffxDestroyContext(&ctx, nullptr);
    ctx = nullptr;
}

// under g_lock
bool MakeUpscaler(ffxContext& ctx, uint32_t w, uint32_t h) {
    ffxCreateBackendDX12Desc dx12{};
    dx12.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12;
    dx12.device = g_device;
    ffxCreateContextDescUpscaleVersion version{};
    version.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE_VERSION;
    version.header.pNext = g_vulkan ? vulkan::Backend() : &dx12.header;
    version.version = FFX_UPSCALER_VERSION;
    ffxCreateContextDescUpscale d{};
    d.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
    d.header.pNext = &version.header;
    d.flags = FFX_UPSCALE_ENABLE_AUTO_EXPOSURE;
    // Direct3D 12 holds depth as the title draws it, far at 0; Vulkan turned over
    if (!g_vulkan) d.flags |= FFX_UPSCALE_ENABLE_DEPTH_INVERTED;
    d.maxRenderSize = {w, h};
    d.maxUpscaleSize = {w, h};
    d.fpMessage = Message;
    ffxReturnCode_t r = ffxCreateContext(&ctx, &d.header, nullptr);
    if (r == FFX_API_RETURN_OK) return true;
    LOGE("FSR: no upscaler for %ux%u (result %u)", w, h, r);
    ctx = nullptr;
    return false;
}

// under g_lock: the upscaler for an output size, made again when it changes
bool EnsureUpscaler(uint32_t w, uint32_t h) {
    if (g_upscale && g_upscale_w == w && g_upscale_h == h) return true;
    Destroy(g_upscale);
    if (!MakeUpscaler(g_upscale, w, h)) return false;
    g_upscale_w = w;
    g_upscale_h = h;
    return true;
}

// a small context made and dropped builds every shader and pipeline, so picking FSR mid game waits on none
void QueueBuild() {
    gpu::CountQueued(1);
    gpu::Post([] {
        {
            std::lock_guard lock(g_lock);
            ffxContext built = nullptr;
            if (g_status == Status::Ready && MakeUpscaler(built, kBuildSize, kBuildSize)) Destroy(built);
        }
        gpu::CountDone();
    });
}

// the device just set
void Start() {
    // multiplayer has no motion vectors to upscale with
    if (cod3::kMultiplayer) return;
    std::error_code ec;
    if (!std::filesystem::is_directory(app::ExeDir() / "FSR" / "shaders", ec)) {
        g_status = Status::MissingFiles;
        LOGR("FSR: no shaders in the FSR folder");
        return;
    }
    bool available = false;
    {
        std::lock_guard lock(g_lock);
        available = Available();
    }
    g_status = available ? Status::Ready : Status::NotSupported;
    LOGR("FSR: upscaling %s", available ? "available" : "unavailable");
    if (available) QueueBuild();
}

// uav: written by FSR
FfxApiResource Resource(const Image& i, uint32_t state, bool uav = false) {
    if (g_vulkan) return vulkan::Resource(i, state, uav);
    FfxApiResource r = ffxApiGetResourceDX12(i.res, state);
    if (i.format) r.description.format = ffxApiGetSurfaceFormatDX12(DXGI_FORMAT(i.format));
    return r;
}

bool UpscaleOn(void* cmd, const Frame& f) {
    std::lock_guard lock(g_lock);
    if (!EnsureUpscaler(f.output.w, f.output.h)) return false;
    auto now = std::chrono::steady_clock::now();
    float ms = std::chrono::duration<float, std::milli>(now - std::exchange(g_last, now)).count();
    ffxDispatchDescUpscale d{};
    d.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
    d.commandList = cmd;
    d.color = Resource(f.color, FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ);
    d.depth = Resource(f.depth, FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ);
    d.motionVectors = Resource(f.motion, FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ);
    d.output = Resource(f.output, FFX_API_RESOURCE_STATE_UNORDERED_ACCESS, true);
    d.jitterOffset = {f.jitter[0], f.jitter[1]};
    d.motionVectorScale = {float(f.color.w), float(f.color.h)};
    d.renderSize = {f.color.w, f.color.h};
    d.upscaleSize = {f.output.w, f.output.h};
    d.frameTimeDelta = f.reset ? 0.0f : ms;
    d.preExposure = 1.0f;
    d.reset = f.reset;
    d.cameraNear = f.lens.near_plane;
    d.cameraFar = f.lens.far_plane;
    d.cameraFovAngleVertical = f.lens.fov_y;
    d.viewSpaceToMetersFactor = kMetersPerUnit;
    ffxReturnCode_t r = ffxDispatch(&g_upscale, &d.header);
    static bool logged = false;
    if (r != FFX_API_RETURN_OK && !std::exchange(logged, true)) LOGE("FSR: upscale failed (result %u)", r);
    return r == FFX_API_RETURN_OK;
}

// the scene's share of the output at a render resolution: a mode's own, else the percentage
float SceneFraction(uint32_t percent) {
    for (const ModePoint& m : kModes) {
        if (m.percent == percent) return m.fraction;
    }
    return float(percent) / 100.0f;
}

}  // namespace

void SetDevice(ID3D12Device* dev) {
    g_device = dev;
    Start();
}

void SetDevice(VkDevice_T* dev, VkPhysicalDevice_T* gpu, void* get_device_proc) {
    g_vulkan = true;
    vulkan::SetDevice(dev, gpu, get_device_proc);
    Start();
}

bool OnVulkan() { return g_vulkan; }

void Shutdown() {
    std::lock_guard lock(g_lock);
    Destroy(g_upscale);
    g_status = Status::NotSupported;
    g_device = nullptr;
    g_vulkan = false;
}

bool On() { return cod3::Get().fsr && g_status == Status::Ready; }

const char* StatusNote() {
    switch (g_status) {
        case Status::MissingFiles: return " (MISSING FILES)";
        case Status::NotSupported: return " (NOT SUPPORTED)";
        default: return "";
    }
}

float TitleScale(uint32_t guest_h) {
    float scale = app::RenderScale(guest_h);
    if (!On()) return scale;
    // the output's height in whole pixels, so the upscaled target matches the back buffer
    return std::round(scale * float(guest_h) * 100.0f / float(app::Get().render_percent)) / float(guest_h);
}

float SceneScale(uint32_t guest_h) {
    float scale = TitleScale(guest_h);
    if (!On()) return scale;
    uint32_t percent = std::clamp(app::Get().render_percent, kMinPercent, kMaxPercent);
    // whole scene pixels in height, so a mode's own size lands exactly (a third of 2160 is 720)
    return std::round(scale * float(guest_h) * SceneFraction(percent)) / float(guest_h);
}

uint32_t JitterPhases(float title_scale, float scene_scale) {
    float ratio = title_scale / scene_scale;
    return uint32_t(std::ceil(float(gpu::kJitterPhases) * ratio * ratio));
}

bool Upscale(ID3D12GraphicsCommandList* cl, const Frame& f) { return UpscaleOn(cl, f); }
bool Upscale(VkCommandBuffer_T* cmd, const Frame& f) { return UpscaleOn(cmd, f); }

}  // namespace fsr
