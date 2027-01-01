#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>

#include "common/image.h"
#include "common/settings.h"
#include "gpu/shader_object.h"

namespace cod3::dof {

// The final SP depth-of-field mix, identified by its host-order microcode hash.
// The blend correction was first tested in cod3pc's ReXGlue backend:
// https://github.com/alekszverr-jpg/cod3pc
inline constexpr uint64_t kMixShader = 0x5064515E06616089ull;
static_assert(offsetof(gpu::DrawConstants, unused) == 508);

inline bool IsMix(const gpu::Shader* shader) {
    return !kMultiplayer && shader && shader->stage == gpu::ShaderStage::Pixel && shader->hash == kMixShader;
}

// DrawConstants has one unused word at the end of the last float4 register.
// Pass a uniform percentage so changing the setting never compiles a variant.
inline void SetDrawStrength(const gpu::Shader* shader, gpu::DrawConstants& draw) {
    if (IsMix(shader)) draw.unused = uint32_t(std::clamp(Get().depth_of_field_strength, 0, 100));
}

inline bool PatchMix(std::string& hlsl) {
    constexpr std::string_view declaration = "    uint g_blur_ps;\n";
    constexpr std::string_view multiply_add = "float4 vt = xmul(s1, s2) + s3;";
    const size_t constants = hlsl.find(declaration);
    const size_t mix = hlsl.find(multiply_add);
    if (constants == std::string::npos || mix == std::string::npos || constants >= mix ||
        hlsl.find(multiply_add, mix + multiply_add.size()) != std::string::npos) return false;
    // Verify that this MAD exports colour and leaves the alpha assignment alone.
    const size_t next_block = hlsl.find("CommitAlu();", mix);
    if (next_block == std::string::npos) return false;
    for (auto line : {"oC[0].x = vt.x;", "oC[0].y = vt.y;", "oC[0].z = vt.z;", "oC[0].w = 1;"}) {
        if (hlsl.find(line, mix) >= next_block) return false;
    }
    hlsl.insert(mix + multiply_add.size(),
                "\n            if (g_cod3_dof_strength < 100u)"
                " vt.xyz = (xmul(s1, s2) * (float(g_cod3_dof_strength) * 0.01f) + s3).xyz;");
    hlsl.insert(constants + declaration.size(), "    uint g_cod3_dof_strength;\n");
    return true;
}

inline std::string Translate(const gpu::Shader& shader, const gpu::ShaderOptions& options,
                             gpu::ShaderInfo& info, gpu::ShaderTarget target, const gpu::FetchLayouts& layouts) {
    auto hlsl = gpu::TranslateShader(shader.stage, shader.code.data(), shader.code.size(), options, info, target, layouts);
    if (IsMix(&shader)) PatchMix(hlsl);
    return hlsl;
}

}  // namespace cod3::dof
