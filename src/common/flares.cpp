// Lamp flares hidden behind walls. The game looks the depth under each one up in the depth texture, which reaches guest
// memory a frame late here, so a query counts the pixels of a small mark at the flare's depth instead. The depth of
// field's focus reads the texture itself.
#include <algorithm>
#include <array>
#include <cfloat>
#include <mutex>

#include "common/aspect.h"
#include "common/guest_float.h"
#include "common/image.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::CallGuest;
using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(GUEST_ORIG(Game_RestoreDepth));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_SceneDepthAt));
PPC_EXTERN_FUNC(GUEST_ORIG(Game_DrawFlares));

namespace {

using cod3::ByImage;
using cod3::StoreFloat;

constexpr uint32_t kCreateQuery = ByImage(0x822ED158, 0x822BBE78);  // (device, type, count)
constexpr uint32_t kIssueQuery = ByImage(0x822ED390, 0x822BC0B0);   // (query, 2 begins, 1 ends)
constexpr uint32_t kQueryData = ByImage(0x822ED590, 0x822BC2B0);    // (query, out, bytes, flags), 0 once done
constexpr uint32_t kOcclusion = 9;

constexpr uint32_t kSetPixelShader = ByImage(0x822E61A8, 0x822B4F70);
constexpr uint32_t kSetDepthWrite = ByImage(0x822E7398, 0x822B6160);
constexpr uint32_t kSetDepthTest = ByImage(0x822E73C8, 0x822B6190);
constexpr uint32_t kSetColourWrite = ByImage(0x822E7928, 0x822B66F0);
constexpr uint32_t kDrawVertices = ByImage(0x820D0C48, 0x820E2F50);  // (primitive, count, vertices, format)
constexpr uint32_t kTriangleStrip = 6;
constexpr uint32_t kGreaterEqual = 6;

constexpr uint32_t kDevice = ByImage(0x8290F24C, 0x82A8C0FC);
constexpr uint32_t kBoundPixelShader = ByImage(0x825A2230, 0x825B25D0);
constexpr uint32_t kVertexFormat = ByImage(0x8290F910, 0x82A8CC54);  // position, colour, texture coordinate
constexpr uint32_t kDeviceDepth = 10420;        // bit 2 writes, bits 4 to 6 the test
constexpr uint32_t kDeviceColourWrite = 11588;

constexpr uint32_t kLockRect = ByImage(0x822EB938, 0x822BA680);    // (texture, level, out locked rect, rect, flags)
constexpr uint32_t kUnlockRect = ByImage(0x822E9F58, 0x822B8CA0);  // (texture, level)
constexpr uint32_t kDepthCopy = ByImage(0x82A2ABDC, 0x82BCC8AC);   // the scene's depth texture, width and height first
constexpr uint32_t kDepthCopyTexture = 20;

constexpr uint32_t kView = ByImage(0x8290E9A4, 0x82A8C12C);
constexpr uint32_t kViewNear = 1044;
constexpr uint32_t kViewFar = 1048;

constexpr float kWidth = 640;
constexpr float kHeight = 480;

struct Flare {
    uint32_t at = 0;
    uint32_t query = 0;
    uint64_t seen = 0;
    bool wanted = false;
    bool asked = false;
    bool visible = false;
    float x = 0, y = 0, depth = 0;
};
std::mutex g_lock;
std::array<Flare, 64> g_flares;
uint64_t g_frame = 0;
bool g_drawing_flares = false;

// the flare at its guest address, or the one unseen longest
Flare& Find(uint32_t at) {
    for (Flare& f : g_flares) {
        if (f.at == at) return f;
    }
    Flare& f = *std::min_element(g_flares.begin(), g_flares.end(),
                                 [](const Flare& a, const Flare& b) { return a.seen < b.seen; });
    f = {.at = at, .query = f.query, .asked = f.asked};
    return f;
}

// the depth buffer holds 1 at the near plane and 0 at the far one
float DepthAt(float distance) {
    uint32_t view = R32(kView);
    float near_z = GF(view + kViewNear);
    float far_z = GF(view + kViewFar);
    return near_z * (far_z - distance) / (distance * (far_z - near_z));
}

void DrawMark(PPCContext& ctx, uint32_t vertices, const Flare& f) {
    constexpr uint32_t kVertexDwords = 6;
    for (uint32_t i = 0; i < 4; i++) {
        float x = f.x + (i & 1 ? 1 : -1);
        float y = f.y + (i & 2 ? 1 : -1);
        uint32_t v = vertices + i * kVertexDwords * 4;
        StoreFloat(v, x / (kWidth / 2) - 1);
        StoreFloat(v + 4, 1 - y / (kHeight / 2));
        StoreFloat(v + 8, f.depth);
    }
    CallGuest(ctx, kDrawVertices, {kTriangleStrip, 4, vertices, kVertexFormat});
}

// asks the GPU about each flare the last frame drew, and takes the answers that came back
void TestFlares(PPCContext& ctx) {
    static uint32_t scratch = mem::AllocSystem(128);
    uint32_t device = R32(kDevice);
    uint32_t depth = R32(device + kDeviceDepth);
    uint32_t colour_write = R32(device + kDeviceColourWrite);
    CallGuest(ctx, kSetPixelShader, {device, 0});
    W32(kBoundPixelShader, 0);
    CallGuest(ctx, kSetDepthWrite, {device, 0});
    CallGuest(ctx, kSetDepthTest, {device, kGreaterEqual});
    CallGuest(ctx, kSetColourWrite, {device, 0});
    for (Flare& f : g_flares) {
        if (!f.wanted) continue;
        f.wanted = false;
        if (!f.query) f.query = uint32_t(CallGuest(ctx, kCreateQuery, {device, kOcclusion, 1}));
        if (!f.query) continue;
        if (f.asked) {
            if (CallGuest(ctx, kQueryData, {f.query, scratch, 4, 0})) continue;
            f.visible = R32(scratch) != 0;
        }
        CallGuest(ctx, kIssueQuery, {f.query, 2});
        DrawMark(ctx, scratch, f);
        CallGuest(ctx, kIssueQuery, {f.query, 1});
        f.asked = true;
    }
    CallGuest(ctx, kSetColourWrite, {device, colour_write});
    CallGuest(ctx, kSetDepthTest, {device, depth >> 4 & 7});
    CallGuest(ctx, kSetDepthWrite, {device, depth >> 2 & 1});
}

// a lock tells the renderer the CPU reads the texture (d3d9 LockRect), so its resolves come back to guest memory
void MarkDepthRead(PPCContext& ctx) {
    static uint32_t marked = 0;
    static const uint32_t locked = mem::AllocSystem(8);
    uint32_t copy = R32(kDepthCopy);
    uint32_t texture = copy ? R32(copy + kDepthCopyTexture) : 0;
    if (!texture || texture == marked) return;
    marked = texture;
    // the point asked about rides in f1 and f2, which the calls overwrite
    double x = ctx.f[1];
    double y = ctx.f[2];
    CallGuest(ctx, kLockRect, {texture, 0, locked, 0, 0});
    CallGuest(ctx, kUnlockRect, {texture, 0});
    ctx.f[1] = x;
    ctx.f[2] = y;
}

}  // namespace

// draws every flare
PPC_FUNC(GUEST(Game_DrawFlares)) {
    g_drawing_flares = true;
    cod3::FitInWorld(true);
    GUEST_ORIG(Game_DrawFlares)(ctx, base);
    cod3::FitInWorld(false);
    g_drawing_flares = false;
}

// (x, y): how far the scene is there; a flare, r30, hides when that is less than its distance, f30
PPC_FUNC(GUEST(Game_SceneDepthAt)) {
    float x = float(ctx.f[1]);
    float y = float(ctx.f[2]);
    bool on_screen = x >= 0 && x < kWidth && y >= 0 && y < kHeight;
    if (!g_drawing_flares || !on_screen) {
        MarkDepthRead(ctx);
        GUEST_ORIG(Game_SceneDepthAt)(ctx, base);
        return;
    }
    std::lock_guard lock(g_lock);
    Flare& f = Find(uint32_t(ctx.r[30]));
    f.seen = g_frame;
    f.wanted = true;
    f.x = x;
    f.y = y;
    f.depth = DepthAt(float(ctx.f[30]));
    ctx.f[1] = f.visible ? FLT_MAX : 0;
}

// (depth texture): puts the scene's depth back, before anything see through
PPC_FUNC(GUEST(Game_RestoreDepth)) {
    uint32_t texture = uint32_t(ctx.r[3]);
    GUEST_ORIG(Game_RestoreDepth)(ctx, base);
    std::lock_guard lock(g_lock);
    g_frame++;
    bool any = std::any_of(g_flares.begin(), g_flares.end(), [](const Flare& f) { return f.wanted; });
    if (texture && any) TestFlares(ctx);
}
