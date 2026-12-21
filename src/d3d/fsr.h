// AMD FSR 3.1 upscaling on Direct3D 12 and Vulkan, built from the open source AMD FSR SDK; its shaders sit in the FSR
// folder beside the exe
#pragma once
#include <cstdint>

#include "d3d/motion.h"

struct ID3D12Device;
struct ID3D12GraphicsCommandList;
struct ID3D12Resource;
struct VkDevice_T;
struct VkPhysicalDevice_T;
struct VkCommandBuffer_T;
struct VkImage_T;

namespace fsr {

// the device made: what this GPU supports, then every shader and pipeline built on a build thread, which loading
// screens hold for
void SetDevice(ID3D12Device* dev);
// Vulkan's, with its vkGetDeviceProcAddr; the shaders are then built as SPIR-V
void SetDevice(VkDevice_T* dev, VkPhysicalDevice_T* gpu, void* get_device_proc);
bool OnVulkan();
// before the device goes, the GPU done with its work
void Shutdown();

// picked, and this renderer runs it
bool On();
// the menu's note after its name, empty when it runs
const char* StatusNote();

// the render resolutions FSR names a mode for
struct ModePoint {
    uint32_t percent;
    const char* name;
    float fraction;  // the mode's own render size over the output's
};
inline constexpr ModePoint kModes[] = {
    {33, "ULTRA PERFORMANCE", 1.0f / 3}, {50, "PERFORMANCE", 0.5f}, {59, "BALANCED", 1.0f / 1.7f},
    {67, "QUALITY", 1.0f / 1.5f},        {100, "NATIVE AA", 1.0f},
};

// host pixels per title pixel: the render resolution's, with FSR the output's, as only the scene is drawn below it
float TitleScale(uint32_t guest_h);
float SceneScale(uint32_t guest_h);
// jitters before they repeat, more the further a scene pixel is stretched
uint32_t JitterPhases(float title_scale, float scene_scale);

// a resource as FSR reads or writes it: Direct3D's res with the typed DXGI_FORMAT of a typeless one, 0 for its own;
// on Vulkan image with its VkFormat
struct Image {
    ID3D12Resource* res = nullptr;
    uint32_t format = 0;
    uint32_t w = 0;
    uint32_t h = 0;
    VkImage_T* image = nullptr;
};

// one upscale: the scene drawn at the render resolution into output's size
struct Frame {
    Image color;
    Image depth;   // the scene's as the host holds it
    Image motion;  // last frame's uv minus this frame's, jitter left out
    Image output;
    gpu::Lens lens;
    float jitter[2] = {};  // pixels, as the projection was offset
    bool reset = false;    // nothing carries over from the last frame
};

// on the render thread's list, inputs readable by shaders and output in unordered access; false when not run.
// Vulkan: inputs in VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, output in VK_IMAGE_LAYOUT_GENERAL
bool Upscale(ID3D12GraphicsCommandList* cl, const Frame& f);
bool Upscale(VkCommandBuffer_T* cmd, const Frame& f);

}  // namespace fsr
