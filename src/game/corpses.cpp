// Number of Corpses. The game has Call of Duty 2's setting, ai_corpseCount, but cuts it to the 16 rows of a table.
#include "common/play.h"
#include "common/settings.h"
#include "xdk/hle.h"

using kernel::R32;
using kernel::R8;

PPC_EXTERN_FUNC(__imp__sub_823E3068);

namespace {

constexpr uint32_t kEntities = 0x82A35CD4;  // pointers, 0 where one was deleted
constexpr uint32_t kEntityCount = 0x82A45CD4;
constexpr uint32_t kDeleteEntity = 0x8253D1A0;  // (entity, 0)
constexpr uint32_t kCorpseRows = 0x82A514C0;    // the table, an entity's handle first

// an entity, its type in the first byte
constexpr uint8_t kCorpseType = 13;
constexpr uint32_t kPlace = 336;

struct Corpses {
    uint32_t count = 0;
    uint32_t farthest = 0;  // from the player
};

float DistanceSquared(uint32_t a, uint32_t b) {
    float sum = 0;
    for (uint32_t axis = 0; axis < 12; axis += 4) {
        float d = GF(a + kPlace + axis) - GF(b + kPlace + axis);
        sum += d * d;
    }
    return sum;
}

Corpses FindCorpses() {
    Corpses found;
    float farthest = 0;
    uint32_t count = R32(kEntityCount);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t entity = R32(kEntities + i * 4);
        if (!entity || R8(entity) != kCorpseType) continue;
        found.count++;
        float distance = DistanceSquared(entity, cod3::Player());
        if (found.farthest && distance <= farthest) continue;
        found.farthest = entity;
        farthest = distance;
    }
    return found;
}

void KeepCorpses(PPCContext& ctx, uint32_t limit) {
    for (Corpses found = FindCorpses(); found.count > limit; found = FindCorpses()) {
        kernel::CallGuest(ctx, kDeleteEntity, {found.farthest, 0});
    }
}

}  // namespace

// (entity): a dead soldier becomes a corpse
PPC_FUNC(sub_823E3068) {
    KeepCorpses(ctx, cod3::Get().corpses - 1);
    kernel::W32(kCorpseRows, 0);  // a free row, or the game deletes a corpse for one; only used in this call
    __imp__sub_823E3068(ctx, base);
}

// each server frame: a lowered setting
PPC_FUNC(sub_8253F8A0) { KeepCorpses(ctx, cod3::Get().corpses); }

// a level's script clears them
PPC_FUNC(sub_823CC598) { KeepCorpses(ctx, 0); }
