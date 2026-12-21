// the game's menus, their rows and the texts and pictures on them, as its own code reaches them; guest thread
#pragma once
#include <cstdint>
#include <string_view>

#include "kernel/memory.h"
#include "xdk/hle.h"

namespace cod3 {

// a menu
inline constexpr uint32_t kRows = 0x04;
inline constexpr uint32_t kSelected = 0x22;
inline constexpr uint32_t kRowCount = 0x26;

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
