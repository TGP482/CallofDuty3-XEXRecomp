// The shaders and pipelines draws ask for, recorded beside the exe as hashes, options and render state, no microcode;
// the copy in src/d3d ships inside the exe. A loading screen builds those whose shaders the title has created, for
// all three renderers, and as TAA and FSR 3 draw them too, so picking either mid game waits on no build.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "gpu/shaders.h"

namespace gpu {

struct Shader;

inline constexpr size_t kListedKeyBytes = 96;  // Direct3D 12's PipelineKey
inline constexpr size_t kListedLayouts = 16;

// a Direct3D 12 pipeline: its shaders by Shader::hash with their options, its key without the DXIL hashes and with
// the title's sample count in place of the host's
struct ListedPipeline {
    uint64_t vs = 0;
    uint64_t ps = 0;  // 0 none
    ShaderOptions vs_opt;
    ShaderOptions ps_opt;
    uint8_t key[kListedKeyBytes] = {};
    uint8_t layout_count = 0;  // the vertex shader's
    uint8_t unused[7] = {};
    FetchLayout layouts[kListedLayouts];
};

// a Direct3D 11 or Vulkan variant
struct ListedVariant {
    uint64_t shader = 0;
    uint8_t target = 0;  // ShaderTarget
    uint8_t layout_count = 0;
    uint8_t unused[6] = {};
    ShaderOptions opt;
    FetchLayout layouts[kListedLayouts];
};

// off until the title turns it on: only an image that lists its shaders keeps them
void RecordLists();
void RecordPipeline(const ListedPipeline& p);
void RecordVariant(ShaderTarget target, uint64_t shader, const ShaderOptions& opt, const FetchLayouts& layouts = {});

// on a build thread: Direct3D 12 makes a listed pipeline from its shaders' DXIL
using PipelineMaker = void (*)(const ListedPipeline& p, const std::vector<uint8_t>& vs,
                               const std::vector<uint8_t>* ps);

// every renderer's shaders build whichever draws; a Direct3D 12 renderer started also makes the pipelines, again
// after a swap
void ListFor(PipelineMaker maker);
void SetBarycentrics(bool supported);  // a DXIL or SPIR-V renderer's device; SPIR-V and DXIL pixel shaders take it
void QueueListed(const Shader& s);  // the title created it
void StartListed();  // the first loading screen: whatever has its shaders starts building

struct ListedProgress {
    uint32_t done = 0;
    uint32_t queued = 0;
};
ListedProgress Listed();
// builds a renderer queues itself, which a loading screen holds for with the listed ones
void CountQueued(uint32_t builds);
void CountDone();
// the passes of TAA and FSR 3 into target's shader cache, picked or not
void QueueTemporalPasses(ShaderTarget target);
// in d3d12.cpp: e as TAA and FSR 3 draw it, false for a pipeline they leave alone
bool MakeTemporal(ListedPipeline& e);

}  // namespace gpu
