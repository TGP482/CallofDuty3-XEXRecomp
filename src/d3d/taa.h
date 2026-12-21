// TAA over the level's view: the motion vectors its draws left, completed from the depth, then the view blended into
// its history. For every renderer
#pragma once
#include <cstdint>

namespace gpu {

inline constexpr uint32_t kJitterPhases = 8;  // Halton 2 and 3

// the radical inverse of i in base b, 0 to 1
inline float Halton(uint32_t i, uint32_t b) {
    float f = 1;
    float r = 0;
    for (; i; i /= b) {
        f /= float(b);
        r += f * float(i % b);
    }
    return r;
}

// the motion the view's draws wrote, with the depth reprojected from last frame's camera where none did.
// reproject: a title clip position to last frame's; ndc: a pixel centre to the title's ndc; zuv: z = (raw - y) / x,
// then the title's ndc to the target's uv
inline constexpr char kMotionHlsl[] = R"(
cbuffer M : register(b1) {
    row_major float4x4 reproject;
    float4 ndc;
    float4 zuv;
};
Texture2D<float> depth : register(t0);
Texture2D<float2> drawn : register(t1);
float4 vs(uint id : SV_VertexID) : SV_Position {
    float2 t = float2((id << 1) & 2, id & 2);
    return float4(t * float2(2, -2) + float2(-1, 1), 0, 1);
}
float2 motion(float4 pos : SV_Position) : SV_Target {
    int3 p = int3(pos.xy, 0);
    float2 m = drawn.Load(p);
    if (m.x < 16384) return m;
    float2 n = pos.xy * ndc.xy + ndc.zw;
    float4 last = mul(float4(n, (depth.Load(p) - zuv.y) / zuv.x, 1), reproject);
    float2 mv = (last.xy / last.w - n) * zuv.zw;
    return last.w > 0 ? clamp(mv, -2, 2) : 2;
}
)";

// the view blended into its history where its motion carries it back, the history clipped to the view around
inline constexpr char kTaaHlsl[] = R"(
cbuffer P : register(b1) { float4 p0; float4 p1; };
Texture2D scene : register(t0);
Texture2D history : register(t1);
Texture2D<float2> motion : register(t2);
SamplerState ls : register(s0);
float4 vs(uint id : SV_VertexID) : SV_Position {
    float2 t = float2((id << 1) & 2, id & 2);
    return float4(t * float2(2, -2) + float2(-1, 1), 0, 1);
}
float3 ycocg(float3 c) {
    return float3(dot(c, float3(0.25, 0.5, 0.25)), dot(c, float3(0.5, 0, -0.5)), dot(c, float3(-0.25, 0.5, -0.25)));
}
float3 rgb(float3 c) {
    return float3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z);
}
// Catmull Rom from nine bilinear taps, so the history stays sharp as it moves
float3 history_at(float2 uv, float2 size) {
    float2 p = uv * size - 0.5;
    float2 f = frac(p);
    float2 c = (floor(p) + 0.5) / size;
    float2 w0 = f * (-0.5 + f * (1 - 0.5 * f));
    float2 w1 = 1 + f * f * (-2.5 + 1.5 * f);
    float2 w2 = f * (0.5 + f * (2 - 1.5 * f));
    float2 w3 = f * f * (-0.5 + 0.5 * f);
    float2 at[3] = {c - 1 / size, c + w2 / (w1 + w2) / size, c + 2 / size};
    float2 w[3] = {w0, w1 + w2, w3};
    float3 r = 0;
    for (int y = 0; y < 3; y++) {
        for (int x = 0; x < 3; x++) r += history.SampleLevel(ls, float2(at[x].x, at[y].y), 0).rgb * w[x].x * w[y].y;
    }
    return max(r, 0);
}
// p0.xy the jitter in uv, p0.z 1 when the history holds nothing
float4 taa(float4 pos : SV_Position) : SV_Target {
    int2 px = int2(pos.xy);
    float2 size;
    scene.GetDimensions(size.x, size.y);
    float2 uv = pos.xy / size;
    // alpha is the view's own, unjittered
    float alpha = scene.SampleLevel(ls, uv + p0.xy, 0).a;
    float3 c = ycocg(scene.Load(int3(px, 0)).rgb);
    float3 sum = 0;
    float3 sq = 0;
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            float3 n = ycocg(scene.Load(int3(clamp(px + int2(x, y), 0, int2(size) - 1), 0)).rgb);
            sum += n;
            sq += n * n;
        }
    }
    float2 mv = motion.Load(int3(px, 0));
    float2 last = uv + mv;
    if (p0.z > 0 || any(abs(mv) >= 2) || any(last != saturate(last))) return float4(rgb(c), alpha);
    float3 mean = sum / 9;
    float3 spread = sqrt(max(sq / 9 - mean * mean, 0)) * 1.25 + 1e-5;
    float3 h = ycocg(history_at(last, size));
    float3 v = abs(h - mean) / spread;
    float out_by = max(v.x, max(v.y, v.z));
    if (out_by > 1) h = mean + (h - mean) / out_by;
    // weighted by inverse luma so bright specks don't flicker
    float wc = 0.1 / (1 + c.x);
    float wh = 0.9 / (1 + h.x);
    return float4(rgb((c * wc + h * wh) / (wc + wh)), alpha);
}
)";

}  // namespace gpu
