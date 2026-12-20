// Quit on the main menu, in place of the Xbox Live Marketplace row.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstring>
#include <string>

#include "app/app.h"
#include "common/dialog.h"
#include "common/translations.h"
#include "cpu/dispatch.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::CallGuest;
using kernel::R32;
using kernel::R8;

PPC_EXTERN_FUNC(__imp__sub_824BE868);
PPC_EXTERN_FUNC(__imp__sub_824C40B8);
PPC_EXTERN_FUNC(__imp__sub_824E56B8);

namespace {

constexpr uint32_t kMarketplaceRow = 4;

constexpr uint32_t kMainMenu = 0x82071DDC;  // vtable
constexpr uint32_t kRows = 0x04;
constexpr uint32_t kPanel = 0x3C;
constexpr uint32_t kLeaving = 0x48;  // a byte

// a row
constexpr uint32_t kRowMenu = 0x04;
constexpr uint32_t kSetRowText = 0x30;  // vtable slot, (name, or the text itself)

uint32_t QuitRow(uint32_t menu) { return R32(R32(menu + kRows) + kMarketplaceRow * 4); }

bool IsQuitRow(uint32_t row) {
    uint32_t menu = R32(row + kRowMenu);
    return menu && R32(menu) == kMainMenu && row == QuitRow(menu);
}

uint32_t GuestText(const char* text) {
    size_t bytes = std::strlen(text) + 1;
    uint32_t at = mem::AllocSystem(uint32_t(bytes));
    std::memcpy(kernel::HostPtr(at), text, bytes);
    return at;
}

void Quit(PPCContext& ctx, uint8_t*) {
    PostMessageW(static_cast<HWND>(app::Window()), WM_CLOSE, 0, 0);
    ctx.r[3] = 1;
}

void AskToQuit(PPCContext& ctx) {
    static const uint32_t message = GuestText(cod3::GameWords("Are you sure you want to quit?").c_str());
    static const uint32_t quit = dispatch::HostThunk(Quit);
    cod3::AskYesNo(ctx, message, quit);
}

}  // namespace

// (main menu, panel): makes its rows
PPC_FUNC(sub_824E56B8) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824E56B8(ctx, base);
    static const uint32_t text = GuestText(cod3::GameWords("QUIT").c_str());
    uint32_t row = QuitRow(menu);
    CallGuest(ctx, R32(R32(row) + kSetRowText), {row, text});
}

// (row, disabled): the main menu greys the marketplace out each frame without Xbox Live
PPC_FUNC(sub_824BE868) {
    if (IsQuitRow(uint32_t(ctx.r[3]))) ctx.r[4] = 0;
    __imp__sub_824BE868(ctx, base);
}

// (main menu, row): the row picked
PPC_FUNC(sub_824C40B8) {
    uint32_t menu = uint32_t(ctx.r[3]);
    if (uint32_t(ctx.r[4]) != kMarketplaceRow) return __imp__sub_824C40B8(ctx, base);
    if (R32(menu + kPanel) && !R8(menu + kLeaving)) AskToQuit(ctx);
}
