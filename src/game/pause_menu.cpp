// The pause menu without Select Storage Device, Quit takes its place.
#include <cstring>

#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::CallGuest;
using kernel::R16;
using kernel::R32;
using kernel::R8;

PPC_EXTERN_FUNC(__imp__sub_824BD668);
PPC_EXTERN_FUNC(__imp__sub_824CD768);
PPC_EXTERN_FUNC(__imp__sub_824E6640);
PPC_EXTERN_FUNC(__imp__sub_824F0B50);

namespace {

constexpr uint32_t kQuitRow = 5;    // the storage device's
constexpr uint32_t kHiddenRow = 6;  // Quit's own

// pause menu
constexpr uint32_t kRows = 0x04;
constexpr uint32_t kSelected = 0x22;
constexpr uint32_t kPanel = 0x38;
constexpr uint32_t kSelect = 0xA4;  // vtable slot, (row, 1)

// a row
constexpr uint32_t kDisabled = 0x16;     // a byte
constexpr uint32_t kSetDisabled = 0x20;  // vtable slots
constexpr uint32_t kSetText = 0x30;      // (name)
constexpr uint32_t kQuitText = 0x8206FD68;
constexpr uint32_t kNoText = 0x82065B28;

constexpr uint32_t kFindPicture = 0x824DFC70;  // (panel, name)
constexpr uint32_t kShowPicture = 0x3C;        // vtable slot, (shown)
constexpr char kHiddenRowPicture[] = "bkg_detail_11";

void CallSlot(PPCContext& ctx, uint32_t object, uint32_t slot, uint32_t value) {
    CallGuest(ctx, R32(R32(object) + slot), {object, value});
}

uint32_t RowAt(uint32_t menu, uint32_t index) { return R32(R32(menu + kRows) + index * 4); }

}  // namespace

// (pause menu, panel): makes its rows
PPC_FUNC(sub_824E6640) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824E6640(ctx, base);
    CallSlot(ctx, RowAt(menu, kQuitRow), kSetText, kQuitText);
    CallSlot(ctx, RowAt(menu, kHiddenRow), kSetText, kNoText);
    CallSlot(ctx, RowAt(menu, kHiddenRow), kSetDisabled, 1);
    static const uint32_t name = [] {
        uint32_t at = mem::AllocSystem(sizeof(kHiddenRowPicture));
        std::memcpy(kernel::HostPtr(at), kHiddenRowPicture, sizeof(kHiddenRowPicture));
        return at;
    }();
    uint32_t picture = uint32_t(CallGuest(ctx, kFindPicture, {R32(menu + kPanel), name}));
    if (picture) CallSlot(ctx, picture, kShowPicture, 0);
}

// (pause menu): greys out what can't be picked now, the storage device among it
PPC_FUNC(sub_824CD768) {
    uint32_t quit = RowAt(uint32_t(ctx.r[3]), kQuitRow);
    __imp__sub_824CD768(ctx, base);
    if (R8(quit + kDisabled)) CallSlot(ctx, quit, kSetDisabled, 0);
}

// (pause menu, up, row before): goes round from the first row to the last and back
PPC_FUNC(sub_824BD668) {
    uint32_t menu = uint32_t(ctx.r[3]);
    bool up = uint8_t(ctx.r[4]) != 0;
    if (!up && uint32_t(ctx.r[5]) == kQuitRow) ctx.r[5] = kHiddenRow;
    __imp__sub_824BD668(ctx, base);
    if (R16(menu + kSelected) == kHiddenRow) CallGuest(ctx, R32(R32(menu) + kSelect), {menu, kQuitRow, 1});
}

// (pause menu, row): the row picked
PPC_FUNC(sub_824F0B50) {
    if (uint32_t(ctx.r[4]) == kQuitRow) ctx.r[4] = kHiddenRow;
    __imp__sub_824F0B50(ctx, base);
}
