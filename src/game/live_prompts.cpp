// Prompts on screen change with the device in use. The game turns their commands into buttons once, as a text is set, so
// each text is kept as the game gave it and set again when it is drawn for the other device or at another HUD scale.
#include <cstring>
#include <string>
#include <unordered_map>

#include "common/hud_text.h"
#include "common/keys.h"
#include "common/widescreen.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::CallGuest;
using kernel::R32;
using kernel::W32;

PPC_EXTERN_FUNC(__imp__sub_824DD630);
PPC_EXTERN_FUNC(__imp__sub_824DD790);
PPC_EXTERN_FUNC(__imp__sub_824DE710);
PPC_EXTERN_FUNC(__imp__sub_824E8098);
PPC_EXTERN_FUNC(__imp__sub_824E8180);

namespace {

using namespace cod3;

// FEMultiLineText
constexpr uint32_t kVtable = 0x82070C84;
constexpr uint32_t kLines = 144;

// the ways it takes a text: characters, or a string with the width to wrap at
constexpr uint32_t kSetPrompt = 0x824E8180;
constexpr uint32_t kSetText = 0x824DD790;
constexpr uint32_t kWrapPrompt = 0x824E8098;
constexpr uint32_t kWrapText = 0x824DD630;

// string: a pointer to its characters, after a header
constexpr uint32_t kStringHeader = 12;
constexpr uint32_t kAssignString = 0x824A8E00;  // (string, characters)

constexpr uint32_t kMaxText = 1024;

struct Prompt {
    std::string text;
    uint32_t setter;
    uint32_t width;
    uint32_t lines;  // the text's own, so another one at its address is not taken for it
    bool keyboard;
    bool buttons;
};
std::unordered_map<uint32_t, Prompt> g_prompts;

const char* Characters(uint32_t at) { return at ? reinterpret_cast<const char*>(kernel::HostPtr(at)) : ""; }

bool HasButtons(const std::string& text) { return text.find_first_of("[~") != std::string::npos; }

void Set(uint32_t setter, PPCFunc* set, uint32_t characters, PPCContext& ctx, uint8_t* base) {
    uint32_t at = uint32_t(ctx.r[3]);
    uint32_t width = uint32_t(ctx.r[5]);
    std::string text = Characters(characters);
    ApplyHudTextScale(at);
    LayOutLines(set, ctx, base);
    if (text.size() < kMaxText) {
        bool buttons = HasButtons(text);
        g_prompts[at] = {std::move(text), setter, width, R32(at + kLines), keys::KbmActive(), buttons};
    } else {
        g_prompts.erase(at);
    }
}

void SetAgain(uint32_t at, const Prompt& p, PPCContext& ctx) {
    static const uint32_t characters = mem::AllocSystem(kMaxText + 4);
    static const uint32_t string = characters + kMaxText;
    std::memcpy(kernel::HostPtr(characters), p.text.c_str(), p.text.size() + 1);
    if (p.setter == kSetPrompt || p.setter == kSetText) {
        CallGuest(ctx, p.setter, {at, characters});
        return;
    }
    W32(string, 0);
    CallGuest(ctx, kAssignString, {string, characters});
    CallGuest(ctx, p.setter, {at, string, p.width});  // which frees the string
}

uint32_t StringCharacters(uint32_t string) { return R32(string) ? R32(string) + kStringHeader : 0; }

}  // namespace

bool cod3::SetTextAgain(PPCContext& ctx, uint32_t at) {
    auto it = g_prompts.find(at);
    if (it == g_prompts.end()) return false;
    Prompt prompt = it->second;
    if (R32(at) != kVtable || R32(at + kLines) != prompt.lines) {
        g_prompts.erase(it);
        return false;
    }
    SetAgain(at, prompt, ctx);
    return true;
}

// (text, characters)
PPC_FUNC(sub_824E8180) { Set(kSetPrompt, __imp__sub_824E8180, uint32_t(ctx.r[4]), ctx, base); }
PPC_FUNC(sub_824DD790) { Set(kSetText, __imp__sub_824DD790, uint32_t(ctx.r[4]), ctx, base); }

// (text, string, width)
PPC_FUNC(sub_824E8098) { Set(kWrapPrompt, __imp__sub_824E8098, StringCharacters(uint32_t(ctx.r[4])), ctx, base); }
PPC_FUNC(sub_824DD630) { Set(kWrapText, __imp__sub_824DD630, StringCharacters(uint32_t(ctx.r[4])), ctx, base); }

// (text, first line, last line): draws it
PPC_FUNC(sub_824DE710) {
    uint32_t at = uint32_t(ctx.r[3]);
    auto it = g_prompts.find(at);
    if (it != g_prompts.end() && it->second.buttons && it->second.keyboard != keys::KbmActive()) SetTextAgain(ctx, at);
    __imp__sub_824DE710(ctx, base);
}
