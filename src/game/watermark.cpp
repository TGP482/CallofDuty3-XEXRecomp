// The watermark at the main menu's bottom left.
#include <cstring>

#include "common/game_text.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(__imp__sub_824EBF78);

namespace {

constexpr char kWatermark[] = "XEX Recomp V1";
constexpr double kTop = 457;  // a line above the bottom margin

}  // namespace

// (main menu): draws it
PPC_FUNC(sub_824EBF78) {
    __imp__sub_824EBF78(ctx, base);
    static const uint32_t text = [] {
        uint32_t at = mem::AllocSystem(sizeof(kWatermark));
        std::memcpy(kernel::HostPtr(at), kWatermark, sizeof(kWatermark));
        return at;
    }();
    cod3::AddGameText(ctx, text, cod3::kTextMargin, kTop);
}
