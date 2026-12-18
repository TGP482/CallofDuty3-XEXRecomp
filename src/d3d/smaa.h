// SMAA over the shown frame: its configuration and the three passes around smaa_shader.h, for every renderer
#pragma once
#include <cstdint>
#include <string>

#include "d3d/smaa_shader.h"

namespace gpu {

enum class SmaaPass { Edges, Weights, Blend };

// each pass alone, its vertex shader named vs: p0 in b1 is 1/w, 1/h, w, h; s0 linear, s1 point
inline constexpr char kSmaaConfig[] = R"(
cbuffer P : register(b1) { float4 metrics; };
#define SMAA_RT_METRICS metrics
#define SMAA_CUSTOM_SL
#define SMAA_THRESHOLD 0.05
#define SMAA_MAX_SEARCH_STEPS 16
#define SMAA_MAX_SEARCH_STEPS_DIAG 8
#define SMAA_CORNER_ROUNDING 25
SamplerState LinearSampler : register(s0);
SamplerState PointSampler : register(s1);
#define SMAATexture2D(tex) Texture2D tex
#define SMAATexturePass2D(tex) tex
#define SMAASampleLevelZero(tex, coord) tex.SampleLevel(LinearSampler, coord, 0)
#define SMAASampleLevelZeroPoint(tex, coord) tex.SampleLevel(PointSampler, coord, 0)
#define SMAASampleLevelZeroOffset(tex, coord, offset) tex.SampleLevel(LinearSampler, coord, 0, offset)
#define SMAASample(tex, coord) tex.Sample(LinearSampler, coord)
#define SMAASamplePoint(tex, coord) tex.Sample(PointSampler, coord)
#define SMAASampleOffset(tex, coord, offset) tex.Sample(LinearSampler, coord, offset)
#define SMAAGather(tex, coord) tex.Gather(LinearSampler, coord, 0)
#define SMAA_FLATTEN [flatten]
#define SMAA_BRANCH [branch]
)";

inline constexpr char kSmaaPasses[] = R"(
Texture2D tex0 : register(t0);
Texture2D tex1 : register(t1);
Texture2D tex2 : register(t2);
// one triangle over the target
float4 Corner(uint id, out float2 uv) {
    uv = float2((id << 1) & 2, id & 2);
    return float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
}
#if SMAA_PASS == 0
struct V { float4 p : SV_Position; float2 uv : TEXCOORD0; float4 o[3] : TEXCOORD1; };
V vs(uint id : SV_VertexID) {
    V o;
    o.p = Corner(id, o.uv);
    SMAAEdgeDetectionVS(o.uv, o.o);
    return o;
}
float4 smaa_edges(V i) : SV_Target { return float4(SMAALumaEdgeDetectionPS(i.uv, i.o, tex0), 0, 0); }
#elif SMAA_PASS == 1
struct V { float4 p : SV_Position; float2 uv : TEXCOORD0; float2 pix : TEXCOORD1; float4 o[3] : TEXCOORD2; };
V vs(uint id : SV_VertexID) {
    V o;
    o.p = Corner(id, o.uv);
    SMAABlendingWeightCalculationVS(o.uv, o.pix, o.o);
    return o;
}
float4 smaa_weights(V i) : SV_Target { return SMAABlendingWeightCalculationPS(i.uv, i.pix, i.o, tex0, tex1, tex2, 0); }
#else
struct V { float4 p : SV_Position; float2 uv : TEXCOORD0; float4 o : TEXCOORD1; };
V vs(uint id : SV_VertexID) {
    V o;
    o.p = Corner(id, o.uv);
    SMAANeighborhoodBlendingVS(o.uv, o.o);
    return o;
}
float4 smaa_blend(V i) : SV_Target { return SMAANeighborhoodBlendingPS(i.uv, i.o, tex0, tex1); }
#endif
)";

inline const char* SmaaEntry(SmaaPass p) {
    static const char* const kEntries[] = {"smaa_edges", "smaa_weights", "smaa_blend"};
    return kEntries[int(p)];
}

// the pass's whole source, made once
inline const std::string& SmaaSource(SmaaPass p) {
    static const std::string kSources[] = {
        std::string(kSmaaConfig) + "#define SMAA_PASS 0\n" + kSmaaHlsl + kSmaaPasses,
        std::string(kSmaaConfig) + "#define SMAA_PASS 1\n" + kSmaaHlsl + kSmaaPasses,
        std::string(kSmaaConfig) + "#define SMAA_PASS 2\n" + kSmaaHlsl + kSmaaPasses,
    };
    return kSources[int(p)];
}

// smaa_textures.h: area 160 x 560 in two channels, search 64 x 16 in one
inline constexpr uint32_t kSmaaAreaW = 160, kSmaaAreaH = 560, kSmaaSearchW = 64, kSmaaSearchH = 16;

}  // namespace gpu
