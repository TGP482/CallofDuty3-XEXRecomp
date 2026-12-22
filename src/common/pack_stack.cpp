// The packs each thread looks names up in. The game keeps six stacks and gives a new thread one that is empty at the
// time, without a lock, so a job thread's first lookup could take the main thread's as it opened a pack.
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace {

constexpr uint32_t kStackBytes = 0x204;  // 128 packs, then how many

}  // namespace

// (packs): the calling thread's stack
PPC_FUNC(GUEST(Game_PackStack)) {
    static thread_local const uint32_t stack = mem::AllocSystem(kStackBytes);
    ctx.r[3] = stack;
}
