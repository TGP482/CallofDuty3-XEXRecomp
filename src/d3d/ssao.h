// Ambient occlusion as Overlord Fix and Pavlov Fix draw it: SAO with 16 spiral taps from the scene depth, a depth
// aware 9 tap blur each way, the second one multiplied into the frame once the opaque surfaces are drawn, so smoke,
// glass, effects and the HUD land on top. GTAO as Saints Row draws it in the first pass's place. For every renderer
#pragma once
#include <cstdint>
#include <string>

namespace gpu {

// p0 in b1 is 1/w, 1/h, w, h of the frame, p1 the view's tan x, tan y, near and far; depth t0, occlusion t1.
// MS reads a multisampled depth's first sample, REVERSED a depth held far at 0
inline constexpr char kSsaoHlsl[] = R"(
cbuffer P : register(b1) { float4 Pixel; float4 View; };
#if MS
Texture2DMS<float> Depth : register(t0);
float RawAt(int2 px) { return Depth.Load(px, 0); }
#else
Texture2D<float> Depth : register(t0);
float RawAt(int2 px) { return Depth.Load(int3(px, 0)); }
#endif
Texture2D<float4> Occlusion : register(t1);

// world units
static const float Radius = 32.0;
static const float Strength = 0.6;

struct O { float4 p : SV_Position; float2 uv : TEXCOORD0; };
O vs(uint id : SV_VertexID) {
    O o;
    o.uv = float2((id << 1) & 2, id & 2);
    o.p = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return o;
}

int2 Texel(float2 uv) { return clamp(int2(uv * Pixel.zw), 0, int2(Pixel.zw) - 1); }

// distance from the eye: the projection keeps near and far as the game's depth
float ViewZ(float2 uv) {
    float d = RawAt(Texel(uv));
#if REVERSED
    d = 1 - d;
#endif
    return View.z * View.w / (View.w - d * (View.w - View.z));
}

bool IsSky(float z) { return z > View.w * 0.99; }

float3 ViewPos(float2 uv) {
    float2 ndc = uv * float2(2, -2) + float2(-1, 1);
    return float3(ndc * View.xy, 1) * ViewZ(uv);
}

float4 occlusion(O i) : SV_Target {
    float3 c = ViewPos(i.uv);
    if (IsSky(c.z)) return 1;
    float3 l = ViewPos(i.uv - float2(Pixel.x, 0));
    float3 r = ViewPos(i.uv + float2(Pixel.x, 0));
    float3 b = ViewPos(i.uv - float2(0, Pixel.y));
    float3 t = ViewPos(i.uv + float2(0, Pixel.y));
    float3 dx = abs(r.z - c.z) < abs(c.z - l.z) ? r - c : c - l;
    float3 dy = abs(t.z - c.z) < abs(c.z - b.z) ? t - c : c - b;
    float3 n = normalize(cross(dy, dx));
    n = dot(n, c) > 0 ? -n : n;

    float2 rad = Radius * 0.5 / (c.z * View.xy);
    float scale = min(1.0, 0.2 / max(rad.x, rad.y));
    rad *= scale;
    float radius = Radius * scale;

    float phi = 6.2831853 * frac(52.9829189 * frac(dot(i.p.xy, float2(0.06711056, 0.00583715))));
    float a = 0;
    [loop]
    for (int k = 0; k < 16; k++) {
        float f = (k + 0.5) / 16.0;
        float g = f * 43.982297 + phi;
        float3 v = (ViewPos(i.uv + float2(cos(g), sin(g)) * rad * f) - c) / radius;
        float vv = dot(v, v);
        float w = max(1.0 - vv, 0.0);
        a += w * w * w * max((dot(v, n) - 0.05) / (vv + 0.01), 0.0);
    }
    return max(0.0, 1.0 - a * 0.25);
}

static const float kDither[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
static const float kHalfPi = 1.5707963;
static const float kMaxSpan = 0.15;  // of the frame's height, the most one pixel's samples may cover

// GTAO (Jimenez 2016) at XeGTAO's high preset: 3 slices, 3 steps a side, squared step spread, falloff over the outer
// 61.5% of the radius, power 2.2. Per slice the highest horizon each side, the visible arc between integrated against
// the normal projected into the slice
float4 gtao(O i) : SV_Target {
    float3 c = ViewPos(i.uv);
    if (IsSky(c.z)) return 1;
    // pixels the radius spans
    float2 rad = Radius * 0.5 / (c.z * View.xy) * Pixel.zw;
    float span = max(rad.x, rad.y);
    if (span < 1) return 1;
    float3 l = ViewPos(i.uv - float2(Pixel.x, 0));
    float3 r = ViewPos(i.uv + float2(Pixel.x, 0));
    float3 b = ViewPos(i.uv - float2(0, Pixel.y));
    float3 t = ViewPos(i.uv + float2(0, Pixel.y));
    float3 dx = abs(r.z - c.z) < abs(c.z - l.z) ? r - c : c - l;
    float3 dy = abs(t.z - c.z) < abs(c.z - b.z) ? t - c : c - b;
    float3 n = normalize(cross(dy, dx));
    n = dot(n, c) > 0 ? -n : n;
    float3 v = normalize(-c);
    float k = min(1, kMaxSpan * Pixel.w / span);
    float R = Radius * k;
    int2 cell = int2(i.p.xy) & 3;
    float slice_noise = kDither[cell.y * 4 + cell.x] / 16;
    float step_noise = kDither[cell.x * 4 + cell.y] / 16;
    float vis = 0;
    for (int s = 0; s < 3; s++) {
        float phi = (s + slice_noise) * (kHalfPi * 2 / 3);
        float3 dir = float3(cos(phi), sin(phi), 0);
        // in pixels; screen y runs down, view y up
        float2 omega = float2(dir.x, -dir.y) * rad * k;
        float3 ortho = dir - dot(dir, v) * v;
        float3 axis = normalize(cross(ortho, v));
        float3 pn = n - axis * dot(n, axis);
        float pn_len = max(length(pn), 1e-4);
        float cos_n = saturate(dot(pn, v) / pn_len);
        float an = sign(dot(ortho, pn)) * acos(cos_n);
        // x: the +omega side, y: the -omega side; lowest is flat along the slice's tangent
        float2 low = float2(cos(an + kHalfPi), cos(an - kHalfPi));
        float2 hc = low;
        for (int j = 0; j < 3; j++) {
            float f = (j + step_noise) / 3;
            // at least 1.3 pixels out, off the centre pixel
            float2 off = omega * (f * f + 1.3 / length(omega)) * Pixel.xy;
            float3 d0 = ViewPos(i.uv + off) - c;
            float3 d1 = ViewPos(i.uv - off) - c;
            float2 len = max(float2(length(d0), length(d1)), 1e-4);
            float2 w = saturate((R - len) / (R * 0.615));
            float2 sc = float2(dot(d0, v), dot(d1, v)) / len;
            hc = max(hc, lerp(low, sc, w));
        }
        float h0 = an + clamp(-acos(hc.y) - an, -kHalfPi, kHalfPi);
        float h1 = an + clamp(acos(hc.x) - an, -kHalfPi, kHalfPi);
        float sin_n = sin(an);
        float arc0 = (cos_n + 2 * h0 * sin_n - cos(2 * h0 - an)) / 4;
        float arc1 = (cos_n + 2 * h1 * sin_n - cos(2 * h1 - an)) / 4;
        vis += pn_len * (arc0 + arc1);
    }
    return pow(saturate(vis / 3), 2.2);
}

float Blur(float2 uv, float2 step) {
    float c = ViewZ(uv);
    float sum = 0;
    float weight = 0;
    [unroll]
    for (int k = -4; k <= 4; k++) {
        float2 t = uv + step * k;
        float q = exp(-k * k * 0.08) * max(0.0, 1.0 - abs(ViewZ(t) - c) / (c * 0.05));
        sum += Occlusion.Load(int3(Texel(t), 0)).r * q;
        weight += q;
    }
    return sum / max(weight, 0.0001);
}

float4 blur_x(O i) : SV_Target { return Blur(i.uv, float2(Pixel.x, 0)); }

// the frame times this
float4 blur_y(O i) : SV_Target {
    float a = lerp(1.0, Blur(i.uv, float2(0, Pixel.y)), Strength);
    return float4(a, a, a, 1);
}
)";

enum class SsaoPass { Occlusion, BlurX, BlurY, Gtao };

inline const char* SsaoEntry(SsaoPass p) {
    static const char* const kEntries[] = {"occlusion", "blur_x", "blur_y", "gtao"};
    return kEntries[int(p)];
}

// AMBIENT OCCLUSION's raw pass: 1 SSAO, 2 GTAO
inline SsaoPass SsaoRaw(uint32_t method) { return method == 2 ? SsaoPass::Gtao : SsaoPass::Occlusion; }

// the source with a multisampled depth or not
inline const std::string& SsaoSource(bool ms, bool reversed) {
    static const std::string kSources[4] = {
        std::string("#define MS 0\n#define REVERSED 0\n") + kSsaoHlsl,
        std::string("#define MS 1\n#define REVERSED 0\n") + kSsaoHlsl,
        std::string("#define MS 0\n#define REVERSED 1\n") + kSsaoHlsl,
        std::string("#define MS 1\n#define REVERSED 1\n") + kSsaoHlsl,
    };
    return kSources[(ms ? 1 : 0) + (reversed ? 2 : 0)];
}

// once a frame, on the frame's own targets: after the scene wrote depth, the first blended draw that tests depth
// without writing it (smoke, glass, effects), or the first that doesn't test depth (the HUD) when the scene has none
struct SsaoFrame {
    bool scene = false;
    bool done = false;

    // RB_DEPTHCONTROL, RB_BLENDCONTROL0 and RB_COLOR_MASK; true runs it before this draw
    bool Before(uint32_t depth, uint32_t blend, uint32_t mask) {
        if (done || !(mask & 0xF)) return false;
        bool test = depth >> 1 & 1;
        bool write = depth >> 2 & 1;
        if (test && write) {
            scene = true;
            return false;
        }
        // one, zero, add on both is no blending
        bool blended = (blend & 0x1FFF1FFF) != 0x00010001;
        if (!scene || (test && !blended)) return false;
        done = true;
        return true;
    }
};

}  // namespace gpu
