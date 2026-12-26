// Rows for the options and pause menus, copied from their panels' last rows: text, background pictures and place.
#include "common/panel_rows.h"

#include <cstring>

#include "common/menu_parts.h"

using kernel::CallGuest;
using kernel::R32;
using kernel::W16;
using kernel::W32;

namespace {

using namespace cod3;

// vtable slots
constexpr uint32_t kTextY = 0x30;
constexpr uint32_t kCopyPicture = 0x48;  // (from)
constexpr uint32_t kSetStyle = ByImage(0xBC, 0xD8);  // a menu's

constexpr uint32_t kMenuBytes = ByImage(0x38, 0x4C);
constexpr uint32_t kPictureBytes = 80;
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
    CallGuest(ctx, SYM(Game_PushBack), {vector, item});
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
    uint32_t picture = uint32_t(CallGuest(ctx, SYM(Game_Alloc), {kPictureBytes}));
    if (!picture) return 0;
    CallGuest(ctx, SYM(Game_NewPicture), {picture});
    CallSlot(ctx, picture, kCopyPicture, from);
    AddToPanel(ctx, panel + kPanelPictures, picture);
    return picture;
}

double cod3::TextY(PPCContext& ctx, uint32_t text) {
    CallSlot(ctx, text, kTextY);
    return ctx.f[1];
}

void cod3::LowerText(PPCContext& ctx, uint32_t text, double by) {
    ctx.f[1] = TextY(ctx, text) + by;
    CallSlot(ctx, text, kSetTextY);
}

void cod3::LowerPicture(PPCContext& ctx, uint32_t picture, double by) {
    double y = PictureY(ctx, picture) + by;
    CallSlot(ctx, picture, kPictureX);
    ctx.f[2] = y;
    CallSlot(ctx, picture, kSetPictureAt);
}

uint32_t cod3::FindPanelText(PPCContext& ctx, uint32_t panel, const char* name) {
    return uint32_t(CallGuest(ctx, SYM(Game_FindPanelText), {panel, GuestText(name)}));
}

uint32_t cod3::FindPanelPicture(PPCContext& ctx, uint32_t panel, const char* name) {
    return uint32_t(CallGuest(ctx, SYM(Game_FindPanelPicture), {panel, GuestText(name)}));
}

cod3::PanelRow cod3::FindPanelRow(PPCContext& ctx, uint32_t panel, const char* text, const char* picture,
                                  const char* second) {
    return {FindPanelText(ctx, panel, text),
            {FindPanelPicture(ctx, panel, picture), second ? FindPanelPicture(ctx, panel, second) : 0}};
}

uint32_t cod3::SwapRows(PPCContext& ctx, uint32_t menu, int count) {
    uint32_t bytes = uint32_t(count) * 4;
    uint32_t rows = uint32_t(CallGuest(ctx, SYM(Game_Alloc), {bytes}));
    std::memset(kernel::HostPtr(rows), 0, bytes);
    uint32_t before = R32(menu + kRows);
    W32(menu + kRows, rows);
    W16(menu + kRowCount, uint16_t(count));
    return before;
}

void cod3::MakeRoom(PPCContext& ctx, uint32_t menu, int count) {
    CallGuest(ctx, SYM(Game_Free), {SwapRows(ctx, menu, count)});
}

uint32_t cod3::MakeRowsMenu(PPCContext& ctx, uint32_t beside, int count, uint32_t style) {
    uint32_t menu = uint32_t(CallGuest(ctx, SYM(Game_Alloc), {kMenuBytes}));
    CallGuest(ctx, SYM(Game_MakeMenu), {menu, R32(beside + kSystem), uint32_t(count), 0x140, 0xF0, 8, 0});
    CallSlot(ctx, menu, kSetStyle, style);
    return menu;
}

void cod3::DeleteRowsMenu(PPCContext& ctx, uint32_t menu) {
    CallGuest(ctx, SYM(Game_DeleteMenu), {menu});
    CallGuest(ctx, SYM(Game_Free), {menu});
}

cod3::PanelRow cod3::CopyRowBelow(PPCContext& ctx, uint32_t panel, const PanelRow& last, const PanelRow& above) {
    PanelRow out;
    out.text = uint32_t(CallSlot(ctx, last.text, kCloneText));
    ctx.f[1] = TextY(ctx, last.text) * 2 - TextY(ctx, above.text);
    CallSlot(ctx, out.text, kSetTextY);
    AddToPanel(ctx, panel + kPanelTexts, out.text);  // as the game's rows, a menu's own text is placed by the menu
    for (int i = 0; i < 2; i++) {
        if (last.pictures[i]) out.pictures[i] = CopyPictureBelow(ctx, panel, last.pictures[i], above.pictures[i]);
    }
    return out;
}

cod3::PanelRow cod3::AddRowBelow(PPCContext& ctx, uint32_t menu, uint32_t panel, const PanelRow& last,
                                 const PanelRow& above, uint32_t index, const char* label) {
    PanelRow out = CopyRowBelow(ctx, panel, last, above);
    CallSlot(ctx, menu, kAddRow, index, out.text, 0);
    CallSlot(ctx, RowAt(menu, int(index)), kSetRowText, GuestText(label));
    return out;
}
