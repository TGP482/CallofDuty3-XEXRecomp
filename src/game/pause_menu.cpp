// The pause menu's Select Storage Device row opens Recomp Settings (options_menu.cpp).
#include <cstring>

#include "common/options_menu.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::CallGuest;
using kernel::R32;
using kernel::R8;

PPC_EXTERN_FUNC(__imp__sub_824CD768);
PPC_EXTERN_FUNC(__imp__sub_824E6640);
PPC_EXTERN_FUNC(__imp__sub_824F0B50);

namespace {

constexpr uint32_t kStorageRow = 5;
constexpr uint32_t kRows = 0x04;  // pause menu

// a row
constexpr uint32_t kDisabled = 0x16;     // a byte
constexpr uint32_t kSetDisabled = 0x20;  // vtable slots
constexpr uint32_t kSetText = 0x30;      // (name, or the text itself)
constexpr char kName[] = "RECOMP SETTINGS";

void CallSlot(PPCContext& ctx, uint32_t object, uint32_t slot, uint32_t value) {
    CallGuest(ctx, R32(R32(object) + slot), {object, value});
}

uint32_t StorageRow(uint32_t menu) { return R32(R32(menu + kRows) + kStorageRow * 4); }

}  // namespace

// (pause menu, panel): makes its rows
PPC_FUNC(sub_824E6640) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824E6640(ctx, base);
    static const uint32_t name = [] {
        uint32_t at = mem::AllocSystem(sizeof(kName));
        std::memcpy(kernel::HostPtr(at), kName, sizeof(kName));
        return at;
    }();
    CallSlot(ctx, StorageRow(menu), kSetText, name);
}

// (pause menu): greys out what can't be picked now, the storage device among it
PPC_FUNC(sub_824CD768) {
    uint32_t row = StorageRow(uint32_t(ctx.r[3]));
    __imp__sub_824CD768(ctx, base);
    if (R8(row + kDisabled)) CallSlot(ctx, row, kSetDisabled, 0);
}

// (pause menu, row): the row picked
PPC_FUNC(sub_824F0B50) {
    if (uint32_t(ctx.r[4]) != kStorageRow) return __imp__sub_824F0B50(ctx, base);
    cod3::OpenRecompSettings(ctx, uint32_t(ctx.r[3]));
}
