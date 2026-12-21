// The bar of the game's own volume and sensitivity rows, copied from the page's panel and moved to the recomp's row.
// The game's bars take no mouse, this one is dragged.
#include "common/menu_slider.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <unordered_map>
#include <utility>

#include "common/aspect.h"
#include "common/menu.h"
#include "common/mouse.h"
#include "common/panel_rows.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::CallGuest;
using kernel::R32;
using kernel::W32;

namespace {

constexpr uint32_t kFillBar = 0x824CCCA8;  // (page, picture, value) f1 the most
constexpr double kFull = 100;
constexpr float kScreenCentre = 320;
constexpr float kGrabMargin = 4;

// a picture, vtable slots
constexpr uint32_t kShow = 0x3C;
constexpr uint32_t kMoveBy = 0xC8;  // (x, y)

// its quads: four vertices of x, y, u, v and colour
constexpr uint32_t kQuads = 0x20;
constexpr uint32_t kQuadCount = 0x28;
constexpr uint32_t kVertices = 0x10;
constexpr uint32_t kVertexBytes = 20;

using Pictures = std::array<uint32_t, 3>;  // edge, track, fill
std::unordered_map<uint32_t, Pictures> g_sliders;  // by panel
uint32_t g_shown = 0;  // the panel showing one
bool g_button = false;  // the mouse's, last frame
bool g_dragging = false;

struct Rect {
    float left, top, right, bottom;
};

void CallSlot(PPCContext& ctx, uint32_t object, uint32_t slot, uint32_t value = 0) {
    CallGuest(ctx, R32(R32(object) + slot), {object, value});
}

uint32_t Vertex(uint32_t picture, uint32_t quad, uint32_t vertex) {
    return R32(R32(picture + kQuads) + quad * 4) + kVertices + vertex * kVertexBytes;
}

Rect Bounds(uint32_t picture) {
    uint32_t first = Vertex(picture, 0, 0);
    Rect out{GF(first), GF(first + 4), GF(first), GF(first + 4)};
    for (uint32_t v = 1; v < 4; v++) {
        uint32_t at = Vertex(picture, 0, v);
        out.left = std::min(out.left, GF(at));
        out.top = std::min(out.top, GF(at + 4));
        out.right = std::max(out.right, GF(at));
        out.bottom = std::max(out.bottom, GF(at + 4));
    }
    return out;
}

// the pause menu's three tracks are one picture, the other two shrink to nothing
void KeepFirstQuad(uint32_t picture) {
    for (uint32_t q = 1; q < R32(picture + kQuadCount); q++) {
        uint32_t first = Vertex(picture, q, 0);
        for (uint32_t v = 1; v < 4; v++) {
            W32(Vertex(picture, q, v), R32(first));
            W32(Vertex(picture, q, v) + 4, R32(first + 4));
        }
    }
}

// null for a panel without one, or made again since
const Pictures* Find(uint32_t panel) {
    auto it = g_sliders.find(panel);
    if (it == g_sliders.end() || !cod3::OnPanel(panel, it->second[0])) return nullptr;
    return &it->second;
}

const Pictures& Ensure(PPCContext& ctx, uint32_t panel, const cod3::SliderParts& parts) {
    if (const Pictures* made = Find(panel)) return *made;
    Pictures& pictures = g_sliders[panel];
    const char* const names[] = {parts.edge, parts.track, parts.fill};
    for (size_t i = 0; i < pictures.size(); i++) {
        pictures[i] = cod3::CopyPanelPicture(ctx, panel, cod3::FindPanelPicture(ctx, panel, names[i]));
        if (pictures[i]) KeepFirstQuad(pictures[i]);
    }
    return pictures;
}

}  // namespace

void cod3::PlaceSlider(PPCContext& ctx, uint32_t panel, const SliderParts& parts, double y, int percent) {
    const Pictures& pictures = Ensure(ctx, panel, parts);
    for (uint32_t picture : pictures) {
        if (!picture) return;
        Rect at = Bounds(picture);
        ctx.f[1] = 0;
        ctx.f[2] = y - (at.top + at.bottom) / 2;
        CallSlot(ctx, picture, kMoveBy);
        CallSlot(ctx, picture, kShow, 1);
    }
    ctx.f[1] = kFull;
    CallGuest(ctx, kFillBar, {0, pictures[2], uint32_t(percent)});
    g_shown = panel;
}

void cod3::HideSlider(PPCContext& ctx, uint32_t panel) {
    g_shown = 0;
    const Pictures* pictures = Find(panel);
    if (!pictures) return;
    for (uint32_t picture : *pictures) {
        if (picture) CallSlot(ctx, picture, kShow, 0);
    }
}

int cod3::DraggedSlider(uint32_t panel) {
    bool button = GetAsyncKeyState(VK_LBUTTON) < 0;
    bool held = std::exchange(g_button, button);
    bool pressed = button && !held;
    if (!button) g_dragging = false;
    std::optional<ScreenPoint> at = MenuPointer();
    const Pictures* pictures = panel == g_shown ? Find(panel) : nullptr;
    if (!at || !pictures) return -1;
    // the panel's own place, before aspect.cpp fits it to the frame
    float x = kScreenCentre + (at->x - kScreenCentre) / float(FitScale());
    Rect bar = Bounds((*pictures)[1]);
    if (pressed) {
        bool across = x >= bar.left - kGrabMargin && x <= bar.right + kGrabMargin;
        g_dragging = across && at->y >= bar.top - kGrabMargin && at->y <= bar.bottom + kGrabMargin;
    }
    if (!g_dragging) return -1;
    float share = std::clamp((x - bar.left) / (bar.right - bar.left), 0.0f, 1.0f);
    return int(std::lround(share * float(kFull) / options::kSliderStep)) * options::kSliderStep;
}
