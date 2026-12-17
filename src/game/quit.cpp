// Quit on the main menu, in place of the Xbox Live Marketplace row.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstring>

#include "app/app.h"
#include "common/play.h"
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

// dialogs, a menu system per client
constexpr uint32_t kDialogs = 0x82A8DFF4;
constexpr uint32_t kMenus = 0x04;
constexpr uint32_t kCurrent = 0x0C;
constexpr uint32_t kDialogBox = 0x34;
constexpr uint32_t kDialogPlayer = 0x3C;
constexpr uint32_t kSelected = 0x22;
constexpr uint32_t kOpenDialog = 0x824D31E0;    // (dialogs, message, 0, 0, title, 1)
constexpr uint32_t kAddAnswer = 0x824C4428;     // (menu, text, callback), which returns whether the dialog closes
constexpr uint32_t kSelectAnswer = 0x824BDDE8;  // (box, answer)
constexpr uint32_t kShowDialog = 0x824CDB28;    // (menu)
constexpr uint32_t kNoTitle = 0x82065B28;
constexpr uint32_t kYes = 0x8206FE30;
constexpr uint32_t kNo = 0x8206FE40;
constexpr uint32_t kJustClose = 0x824BD750;
constexpr uint32_t kNoAnswer = 1;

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

// as the game asks before it leaves a level, with No selected
void AskToQuit(PPCContext& ctx) {
    static const uint32_t message = GuestText("Are you sure you want to quit?");
    static const uint32_t quit = dispatch::HostThunk(Quit);
    uint32_t dialogs = R32(kDialogs + cod3::ClientIndex() * 4);
    CallGuest(ctx, kOpenDialog, {dialogs, message, 0, 0, kNoTitle, 1});
    uint32_t current = R32(dialogs + kCurrent + R32(dialogs + kDialogPlayer) * 4);
    uint32_t menu = R32(R32(dialogs + kMenus) + current * 4);
    CallGuest(ctx, kAddAnswer, {menu, kYes, quit});
    CallGuest(ctx, kAddAnswer, {menu, kNo, kJustClose});
    kernel::W16(menu + kSelected, uint16_t(kNoAnswer));
    CallGuest(ctx, kSelectAnswer, {R32(dialogs + kDialogBox), kNoAnswer});
    CallGuest(ctx, kShowDialog, {menu});
}

}  // namespace

// (main menu, panel): makes its rows
PPC_FUNC(sub_824E56B8) {
    uint32_t menu = uint32_t(ctx.r[3]);
    __imp__sub_824E56B8(ctx, base);
    static const uint32_t text = GuestText("QUIT");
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
