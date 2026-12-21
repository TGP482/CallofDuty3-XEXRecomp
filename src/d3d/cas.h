// AMD FidelityFX CAS over TAA's and FSR 3's frame, a pixel each (github.com/GPUOpen-Effects/FidelityFX-CAS, its
// sharpening without scaling; licence in THIRD_PARTY.md). For every renderer
#pragma once
#include <array>

namespace gpu {

// p.x the sharpening, p.yz the uv the alpha is read over by
inline constexpr char kCasHlsl[] = R"(
cbuffer P : register(b1) { float4 p; float4 unused; };
Texture2D img : register(t0);
Texture2D scene : register(t1);
SamplerState ls : register(s0);
float4 vs(uint id : SV_VertexID) : SV_Position {
    float2 t = float2((id << 1) & 2, id & 2);
    return float4(t * float2(2, -2) + float2(-1, 1), 0, 1);
}
// AMD's approximations by a float's bits
float3 fast_rcp(float3 v) { return asfloat(0x7EF07EBBu - asuint(v)); }
float3 fast_sqrt(float3 v) { return asfloat((asuint(v) >> 1) + 0x1FBC4639u); }
float closer_rcp(float v) {
    float r = asfloat(0x7EF19FFFu - asuint(v));
    return r * (-r * v + 2);
}
float4 cas(float4 pos : SV_Position) : SV_Target {
    int2 at = int2(uint2(pos.xy));
    float3 b = img.Load(int3(at + int2(0, -1), 0)).rgb;
    float3 d = img.Load(int3(at + int2(-1, 0), 0)).rgb;
    float3 e = img.Load(int3(at, 0)).rgb;
    float3 f = img.Load(int3(at + int2(1, 0), 0)).rgb;
    float3 h = img.Load(int3(at + int2(0, 1), 0)).rgb;
    float3 lo = min(min(d, min(e, f)), min(b, h));
    float3 hi = max(max(d, max(e, f)), max(b, h));
    // sharpened less where a neighbour is near black or white; green's weight stands for all three
    float w = fast_sqrt(saturate(min(lo, 1 - hi) * fast_rcp(hi))).g * p.x;
    float3 c = saturate((b * w + d * w + f * w + h * w + e) * closer_rcp(1 + 4 * w));
    float2 size;
    img.GetDimensions(size.x, size.y);
    return float4(c, scene.SampleLevel(ls, pos.xy / size + p.yz, 0).a);
}
)";

inline std::array<float, 8> CasConstants(float alpha_x, float alpha_y) {
    constexpr float kSharpness = -1.0f / 8;  // AMD's default, the least ringing; -1 / 5 the most
    return {kSharpness, alpha_x, alpha_y};
}

}  // namespace gpu
