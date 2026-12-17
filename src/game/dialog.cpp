#include "common/dialog.h"

#include "common/play.h"
#include "xdk/hle.h"

using kernel::CallGuest;
using kernel::R32;

namespace {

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

}  // namespace

void cod3::AskYesNo(PPCContext& ctx, uint32_t message, uint32_t yes) {
    uint32_t dialogs = R32(kDialogs + ClientIndex() * 4);
    CallGuest(ctx, kOpenDialog, {dialogs, message, 0, 0, kNoTitle, 1});
    uint32_t current = R32(dialogs + kCurrent + R32(dialogs + kDialogPlayer) * 4);
    uint32_t menu = R32(R32(dialogs + kMenus) + current * 4);
    CallGuest(ctx, kAddAnswer, {menu, kYes, yes});
    CallGuest(ctx, kAddAnswer, {menu, kNo, kJustClose});
    kernel::W16(menu + kSelected, uint16_t(kNoAnswer));
    CallGuest(ctx, kSelectAnswer, {R32(dialogs + kDialogBox), kNoAnswer});
    CallGuest(ctx, kShowDialog, {menu});
}
