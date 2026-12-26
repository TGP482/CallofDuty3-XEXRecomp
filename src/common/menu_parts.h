// the game's menus, their rows and the texts and pictures on them, as its own code reaches them; guest thread
#pragma once
#include <cstdint>
#include <string_view>

#include "common/image.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace cod3 {

// a menu system
inline constexpr uint32_t kMenus = 0x04;

// a menu
inline constexpr uint32_t kRows = 0x04;
inline constexpr uint32_t kSystem = 0x08;
inline constexpr uint32_t kSelected = 0x22;
inline constexpr uint32_t kRowCount = 0x26;
inline constexpr uint32_t kLocked = 0x30;  // bytes
inline constexpr uint32_t kHeld = 0x32;    // the button held
// its vtable slots
inline constexpr uint32_t kAddRow = 0x10;  // (index, text, delete the text with the row)
inline constexpr uint32_t kPlaySound = 0x1C;
inline constexpr uint32_t kSelect = ByImage(0xA4, 0xC0);  // (row, sound)

// a row
inline constexpr uint32_t kRowText = 0x10;
inline constexpr uint32_t kSetRowText = 0x30;  // vtable slot, (name, or the text itself)

// texts and pictures, vtable slots
inline constexpr uint32_t kShow = 0x3C;
inline constexpr uint32_t kSetText = 0x84;  // (name, or the text itself), copied
inline constexpr uint32_t kSetAlpha = 0x88;
inline constexpr uint32_t kSetTextY = 0x9C;
inline constexpr uint32_t kSetPictureAt = 0x9C;  // (x, y)
inline constexpr uint32_t kPictureX = 0xAC;
inline constexpr uint32_t kPictureY = 0xB0;
inline constexpr uint32_t kCloneText = ByImage(0x120, 0x130);

inline uint32_t RowAt(uint32_t menu, int index) {
    return kernel::R32(kernel::R32(menu + kRows) + uint32_t(index) * 4);
}
inline int RowCount(uint32_t menu) { return int16_t(kernel::R16(menu + kRowCount)); }
inline int Selected(uint32_t menu) { return int16_t(kernel::R16(menu + kSelected)); }

// the method at slot in the object's vtable
inline uint64_t CallSlot(PPCContext& ctx, uint32_t object, uint32_t slot, uint32_t a = 0, uint32_t b = 0,
                         uint32_t c = 0) {
    return kernel::CallGuest(ctx, kernel::R32(kernel::R32(object) + slot), {object, a, b, c});
}

// good until the next one
inline uint32_t GuestText(std::string_view text) {
    constexpr size_t kBytes = 256;
    static const uint32_t at = mem::AllocSystem(kBytes);
    char* out = static_cast<char*>(kernel::HostPtr(at));
    out[text.copy(out, kBytes - 1)] = 0;
    return at;
}

}  // namespace cod3
