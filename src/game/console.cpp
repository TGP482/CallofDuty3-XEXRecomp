// The console's side in the game: its prints, the lines typed into it and the names Tab completes.
#include <algorithm>
#include <cstring>

#include "common/console.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::R32;

PPC_EXTERN_FUNC(__imp__sub_8247E380);

namespace {

constexpr uint32_t kAddText = 0x824644D0;  // (text): appended to the command text the game runs each frame
constexpr uint32_t kLineBytes = 260;  // a typed line, its newline and terminator

// commands: a list of {next, name}
constexpr uint32_t kCommands = 0x829EBA10;
constexpr uint32_t kCommandName = 4;

// dvars: 256 hash chains of {name, ...}, each linked at +40
constexpr uint32_t kDvarChains = 0x829C2108;
constexpr uint32_t kDvarChainCount = 256;
constexpr uint32_t kDvarNext = 40;

std::vector<std::string> Names() {
    std::vector<std::string> names;
    for (uint32_t command = R32(kCommands); command; command = R32(command)) {
        names.push_back(kernel::ReadCString(R32(command + kCommandName)));
    }
    for (uint32_t i = 0; i < kDvarChainCount; i++) {
        for (uint32_t dvar = R32(kDvarChains + i * 4); dvar; dvar = R32(dvar + kDvarNext)) {
            names.push_back(kernel::ReadCString(R32(dvar)));
        }
    }
    return names;
}

void AddText(PPCContext& ctx, std::string line) {
    static const uint32_t text = mem::AllocSystem(kLineBytes);
    line.resize(std::min<size_t>(line.size(), kLineBytes - 2));
    line += '\n';
    std::memcpy(kernel::HostPtr(text), line.c_str(), line.size() + 1);
    kernel::CallGuest(ctx, kAddText, {text});
}

}  // namespace

// (format, ...): the game's prints, their body compiled out
PPC_FUNC(sub_82523A60) { cod3::console::Print(kernel::FormatGuest(ctx, 0)); }

// runs the frame's command text
PPC_FUNC(sub_8247E380) {
    for (std::string& line : cod3::console::TakeCommands()) AddText(ctx, std::move(line));
    if (cod3::console::WantsNames()) cod3::console::SetNames(Names());
    __imp__sub_8247E380(ctx, base);
}
