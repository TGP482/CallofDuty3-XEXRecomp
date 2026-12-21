// Music Volume. The game sets every playing sound's volume each frame, the music's is scaled there.
#include <algorithm>
#include <cstring>
#include <iterator>
#include <string_view>

#include "common/image.h"
#include "common/settings.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::R32;

namespace {

// a playing sound
constexpr uint32_t kSoundId = 0x110;
// a sound's header, and the category it names
constexpr uint32_t kCategory = 0x08;
constexpr uint32_t kCategoryName = 0x108;

// the game's own, over the name in lower case
constexpr uint32_t NameHash(std::string_view name) {
    uint32_t hash = 0;
    for (char c : name) {
        bool upper = c >= 'A' && c <= 'Z';
        hash = hash * 33 + uint32_t(upper ? c + 0x20 : c);
    }
    return hash;
}

// music in another category or none: one track in Mayenne, the rest multiplayer's
constexpr uint32_t kMiscategorised[] = {
    NameHash("MX_Mayenne_HuxleyWounded"),
    NameHash("MX_Credits"),
    NameHash("Music_Mainmenu"),
    NameHash("MX_CTF_MyTeamScore"),
    NameHash("MX_CTF_EnemyTeamScore"),
    NameHash("MX_CTF_FlagTaken"),
    NameHash("MX_CTF_FlagTakenEnemy"),
    NameHash("MX_CTF_FlagDropped"),
    NameHash("MX_SFCTF_FlagTaken"),
    NameHash("MX_SFCTF_FlagTakenEnemy"),
    NameHash("MX_SFCTF_FlagDropped"),
    NameHash("MX_HQ_HQDestroyed"),
    NameHash("MX_HQ_HQDefended"),
    NameHash("MX_HQ_HQReady"),
    NameHash("MX_HQ_HQEstablished"),
};

bool NamedMusic(PPCContext& ctx, uint32_t id) {
    PPCContext before = ctx;  // the hook is inside a function, whose registers the call would change
    uint32_t hash = uint32_t(kernel::CallGuest(ctx, SYM(Game_SoundNameHash), {id}));
    ctx = before;
    return std::find(std::begin(kMiscategorised), std::end(kMiscategorised), hash) != std::end(kMiscategorised);
}

bool IsMusic(PPCContext& ctx, uint32_t playing, uint32_t header) {
    uint32_t category = R32(header + kCategory);
    auto* name = static_cast<const char*>(kernel::HostPtr(category + kCategoryName));
    if (category && !std::strcmp(name, "MUSIC")) return true;
    return NamedMusic(ctx, R32(playing + kSoundId));
}

}  // namespace

// before the mix stores a playing sound's volume (82116BA8, 821289E4), in f0
void ScaleMusic(PPCContext& ctx, uint8_t*) {
    uint32_t percent = cod3::Get().music_volume;
    if (percent == cod3::kMaxMusicVolume) return;
    uint32_t playing = uint32_t(ctx.r[cod3::kMultiplayer ? 25 : 27]);
    uint32_t sound = uint32_t(ctx.r[cod3::kMultiplayer ? 21 : 22]);
    if (IsMusic(ctx, playing, R32(sound))) ctx.f[0] *= double(percent) / cod3::kMaxMusicVolume;
}
