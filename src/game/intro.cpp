// Skips the movies before the title screen: the legal screen, the logos and the attract movie, which still plays when
// the title screen is left alone.
#include "common/settings.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(__imp__sub_824EF308);
PPC_EXTERN_FUNC(__imp__sub_824EF788);

namespace {

constexpr uint32_t kMoviesDue = 0x119;  // a byte of the main menu's
constexpr uint32_t kFinale = 0x8206FB48;  // the ending's name, played here too once the game is finished

bool g_movies_due = false;

}  // namespace

// (main menu): its frame, the movies run inside the first one
PPC_FUNC(sub_824EF788) {
    g_movies_due = kernel::R8(uint32_t(ctx.r[3]) + kMoviesDue) != 0;
    __imp__sub_824EF788(ctx, base);
    g_movies_due = false;
}

// (name, folder): plays a movie to its end
PPC_FUNC(sub_824EF308) {
    bool intro = g_movies_due && uint32_t(ctx.r[3]) != kFinale;
    if (intro && cod3::Get().skip_intros) return;
    __imp__sub_824EF308(ctx, base);
}
