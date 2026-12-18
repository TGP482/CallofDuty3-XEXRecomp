// Prompts name their commands in brackets and their buttons as pictures, on the keyboard both become keys.
// The menus' rows of buttons are left out there, as Call of Duty 2 has none.
// Tutorials that name the sticks are reworded as the game looks them up.
#include <algorithm>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>

#include "common/keys.h"
#include "common/play.h"
#include "common/prompts.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(__imp__sub_824DE290);
PPC_EXTERN_FUNC(__imp__sub_824D8108);
PPC_EXTERN_FUNC(__imp__sub_8252A638);

namespace {

using namespace cod3;

constexpr uint32_t kPrompt = 0x82A8E380;  // the translated text, which its caller copies
constexpr uint32_t kPromptLength = 510;   // after it, 16 bit
constexpr uint32_t kMaxText = 509;
constexpr uint32_t kScratch = 0x210;  // stack for a text, and under it what a caller leaves its callee
constexpr uint32_t kLinkArea = 0x80;

char* Text(uint32_t at) { return reinterpret_cast<char*>(kernel::HostPtr(at)); }

uint32_t Store(uint32_t at, const std::string& text) {
    uint32_t length = std::min(uint32_t(text.size()), kMaxText);
    std::memcpy(Text(at), text.data(), length);
    Text(at)[length] = 0;
    return length;
}

// a copy of a text in guest memory, one per text the game keeps
uint32_t Copy(uint32_t text, const std::string& words) {
    static std::mutex lock;
    static std::unordered_map<uint32_t, uint32_t> copies;
    std::lock_guard hold(lock);
    uint32_t& copy = copies[text];
    if (!copy) copy = mem::AllocSystem(kMaxText + 1);
    if (copy) Store(copy, words);
    return copy;
}

}  // namespace

// (text): puts button pictures in place of the commands
PPC_FUNC(sub_824DE290) {
    uint32_t text = uint32_t(ctx.r[3]);
    if (!text || !keys::KbmActive()) return __imp__sub_824DE290(ctx, base);
    std::string prompt = IsButtonRow(Text(text)) ? "" : Text(text);
    size_t action = prompt.find(kBattleToken);
    if (action != std::string::npos) prompt.replace(action, std::strlen(kBattleToken), BattleButton());
    prompt = KeyIcons(KeyPrompts(prompt), InBattleAction(), BothTriggers());
    kernel::W16(kPrompt + kPromptLength, uint16_t(Store(kPrompt, prompt)));
    ctx.r[3] = kPrompt;
}

// (line, text, font, ...): a line of text, pictures between
PPC_FUNC(sub_824D8108) {
    uint32_t text = uint32_t(ctx.r[4]);
    if (!text || !keys::KbmActive() || !std::strchr(Text(text), '~')) return __imp__sub_824D8108(ctx, base);
    uint64_t stack = ctx.r[1];
    uint32_t scratch = uint32_t(stack) - kScratch;
    std::string line = IsButtonRow(Text(text)) ? "" : KeyIcons(Text(text), InBattleAction(), BothTriggers());
    Store(scratch, line);
    ctx.r[1] = scratch - kLinkArea;
    kernel::W32(scratch - kLinkArea, uint32_t(stack));
    ctx.r[4] = scratch;
    __imp__sub_824D8108(ctx, base);
    ctx.r[1] = stack;
}

// (texts, name): a text by its name, the console's own first
PPC_FUNC(sub_8252A638) {
    __imp__sub_8252A638(ctx, base);
    uint32_t text = uint32_t(ctx.r[3]);
    if (!text || !keys::KbmActive()) return;
    std::string tutorial = KeyTutorial(Text(text), InBattleAction(), BothTriggers());
    if (uint32_t copy = tutorial.empty() ? 0 : Copy(text, tutorial)) ctx.r[3] = copy;
}
