// Rows for the options and pause menus, copied from their panels' last rows: text, background pictures and place.
#include "common/panel_rows.h"

#include <algorithm>
#include <cstring>

#include "common/menu_parts.h"

using kernel::CallGuest;
using kernel::R32;
using kernel::W16;
using kernel::W32;

namespace {

using namespace cod3;

constexpr uint32_t kAddRow = 0x10;  // a menu's vtable slot, (index, text, delete the text with the row)

constexpr uint32_t kSetRowText = 0x30;  // a row's, (name, or the text itself)

// texts and pictures, vtable slots
constexpr uint32_t kTextY = 0x30;
constexpr uint32_t kShow = 0x3C;
constexpr uint32_t kSetTextY = 0x9C;
constexpr uint32_t kSetPictureAt = 0x9C;  // (x, y)
constexpr uint32_t kPictureX = 0xAC;
constexpr uint32_t kPictureY = 0xB0;
constexpr uint32_t kCopyPicture = 0x48;  // (from)
constexpr uint32_t kCloneText = 0x120;

constexpr uint32_t kFindText = 0x824D07D0;  // (panel, name)
constexpr uint32_t kFindPicture = 0x824DFC70;
constexpr uint32_t kAlloc = 0x820CC1D0;
constexpr uint32_t kFree = 0x820CC468;
constexpr uint32_t kNewPicture = 0x824C8498;  // (memory)
constexpr uint32_t kPictureBytes = 80;
constexpr uint32_t kQuads = 0x20;  // a picture's
constexpr uint32_t kQuadCount = 0x28;
constexpr uint32_t kVertices = 0x10;
constexpr uint32_t kVertexBytes = 20;
constexpr uint32_t kPushBack = 0x820AF568;  // (vector, item pointer)
// vectors of the panel's parts, which it draws and deletes
constexpr uint32_t kPanelPictures = 0x0;
constexpr uint32_t kPanelPictureCount = 0x8;
constexpr uint32_t kPanelTexts = 0xC;

double PictureY(PPCContext& ctx, uint32_t picture) {
    CallSlot(ctx, picture, kPictureY);
    return ctx.f[1];
}

void AddToPanel(PPCContext& ctx, uint32_t vector, uint32_t part) {
    static const uint32_t item = mem::AllocSystem(4);
    W32(item, part);
    CallGuest(ctx, kPushBack, {vector, item});
}

uint32_t CopyPictureBelow(PPCContext& ctx, uint32_t panel, uint32_t from, uint32_t above) {
    uint32_t picture = CopyPanelPicture(ctx, panel, from);
    if (!picture) return 0;
    double y = PictureY(ctx, from) * 2 - PictureY(ctx, above);
    CallSlot(ctx, from, kPictureX);
    ctx.f[2] = y;
    CallSlot(ctx, picture, kSetPictureAt);
    CallSlot(ctx, picture, kShow, 1);
    return picture;
}

}  // namespace

bool cod3::OnPanel(uint32_t panel, uint32_t picture) {
    for (uint32_t i = 0; i < R32(panel + kPanelPictureCount); i++) {
        if (R32(R32(panel + kPanelPictures) + i * 4) == picture) return true;
    }
    return false;
}

uint32_t cod3::CopyPanelPicture(PPCContext& ctx, uint32_t panel, uint32_t from) {
    uint32_t picture = uint32_t(CallGuest(ctx, kAlloc, {kPictureBytes}));
    if (!picture) return 0;
    CallGuest(ctx, kNewPicture, {picture});
    CallSlot(ctx, picture, kCopyPicture, from);
    AddToPanel(ctx, panel + kPanelPictures, picture);
    return picture;
}

double cod3::TextY(PPCContext& ctx, uint32_t text) {
    CallSlot(ctx, text, kTextY);
    return ctx.f[1];
}

uint32_t cod3::QuadCount(uint32_t picture) { return R32(picture + kQuadCount); }

uint32_t cod3::QuadVertex(uint32_t picture, uint32_t quad, uint32_t vertex) {
    return R32(R32(picture + kQuads) + quad * 4) + kVertices + vertex * kVertexBytes;
}

cod3::Bounds cod3::QuadBounds(uint32_t picture, uint32_t quad) {
    uint32_t first = QuadVertex(picture, quad, 0);
    Bounds out{GF(first), GF(first + 4), GF(first), GF(first + 4)};
    for (uint32_t v = 1; v < 4; v++) {
        uint32_t at = QuadVertex(picture, quad, v);
        out.left = std::min(out.left, GF(at));
        out.top = std::min(out.top, GF(at + 4));
        out.right = std::max(out.right, GF(at));
        out.bottom = std::max(out.bottom, GF(at + 4));
    }
    return out;
}

uint32_t cod3::FindPanelText(PPCContext& ctx, uint32_t panel, const char* name) {
    return uint32_t(CallGuest(ctx, kFindText, {panel, GuestText(name)}));
}

uint32_t cod3::FindPanelPicture(PPCContext& ctx, uint32_t panel, const char* name) {
    return uint32_t(CallGuest(ctx, kFindPicture, {panel, GuestText(name)}));
}

void cod3::MakeRoom(PPCContext& ctx, uint32_t menu, int count) {
    uint32_t bytes = uint32_t(count) * 4;
    uint32_t rows = uint32_t(CallGuest(ctx, kAlloc, {bytes}));
    std::memset(kernel::HostPtr(rows), 0, bytes);
    CallGuest(ctx, kFree, {R32(menu + kRows)});
    W32(menu + kRows, rows);
    W16(menu + kRowCount, uint16_t(count));
}

cod3::PanelRow cod3::AddRowBelow(PPCContext& ctx, uint32_t menu, uint32_t panel, const PanelRow& last,
                                 const PanelRow& above, uint32_t index, const char* label) {
    PanelRow out;
    out.text = uint32_t(CallSlot(ctx, last.text, kCloneText));
    ctx.f[1] = TextY(ctx, last.text) * 2 - TextY(ctx, above.text);
    CallSlot(ctx, out.text, kSetTextY);
    AddToPanel(ctx, panel + kPanelTexts, out.text);  // as the game's rows, a menu's own text is placed by the menu
    CallSlot(ctx, menu, kAddRow, index, out.text, 0);
    CallSlot(ctx, RowAt(menu, int(index)), kSetRowText, GuestText(label));
    for (int i = 0; i < 2; i++) {
        if (last.pictures[i]) out.pictures[i] = CopyPictureBelow(ctx, panel, last.pictures[i], above.pictures[i]);
    }
    return out;
}
