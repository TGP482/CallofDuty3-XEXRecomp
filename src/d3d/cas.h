// AMD CAS over TAA's and FSR 3's frame, a pixel each: the pass around cas_shader.h. For every renderer
#pragma once
#include <array>
#include <cmath>
#include <string>

#include "d3d/cas_shader.h"

namespace gpu {

inline constexpr char kCasDefines[] = "#define A_GPU 1\n#define A_HLSL 1\n";

inline constexpr char kCasLoad[] = R"(
cbuffer P : register(b1) { uint4 const1; float4 alpha_shift; };
Texture2D img : register(t0);
Texture2D scene : register(t1);
SamplerState ls : register(s0);
AF3 CasLoad(ASU2 p) { return img.Load(int3(p, 0)).rgb; }
void CasInput(inout AF1 r, inout AF1 g, inout AF1 b) {}
)";

inline constexpr char kCasPass[] = R"(
float4 vs(uint id : SV_VertexID) : SV_Position {
    float2 t = float2((id << 1) & 2, id & 2);
    return float4(t * float2(2, -2) + float2(-1, 1), 0, 1);
}
float4 cas(float4 pos : SV_Position) : SV_Target {
    AF3 c;
    // sharpening alone reads no scaling constants
    CasFilter(c.r, c.g, c.b, AU2(pos.xy), AU4(0, 0, 0, 0), const1, true);
    float2 size;
    img.GetDimensions(size.x, size.y);
    return float4(c, scene.SampleLevel(ls, pos.xy / size + alpha_shift.xy, 0).a);
}
)";

inline const std::string& CasSource() {
    static const std::string kSource = std::string(kCasDefines) + kFfxA + kCasLoad + kFfxCas + kCasPass;
    return kSource;
}

// b1: CasSetup (ffx_cas.h) without scaling, then the uv the alpha is read over by
inline std::array<float, 8> CasConstants(float alpha_x, float alpha_y) {
    constexpr float kSharpness = 0.0f;  // AMD's default, the least ringing
    float sharp = -1.0f / std::lerp(8.0f, 5.0f, kSharpness);
    return {sharp, 0, 8, 0, alpha_x, alpha_y, 0, 0};
}

}  // namespace gpu
