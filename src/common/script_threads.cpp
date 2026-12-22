// The level scripts' threads, run in turns by 824A6150 (824C5298 in multiplayer). To wait, a script has the game copy
// its guest stack away and longjmps to the runner, which later copies the stack back and jumps into the middle of the
// script's code. Host frames can't be copied, so each script gets a fiber, where its frames stay while it waits.
#include <xmmintrin.h>

#include <algorithm>
#include <iterator>
#include <unordered_map>

#include "common/image.h"
#include "common/win32.h"
#include "cpu/dispatch.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(GUEST_ORIG(Game_RunScript));
PPC_EXTERN_FUNC(GUEST(Crt_LongJmp));

namespace {

using cod3::ByImage;

constexpr uint32_t kRunnerJump = ByImage(0x829EB1C0, 0x82B7C3B0);     // its jmp_buf, where every wait and kill ends
constexpr uint32_t kCurrentScript = ByImage(0x82A9097C, 0x82C72FCC);  // the script thread whose turn it is
constexpr uint32_t kMultiplayerWaits[] = {0x821DE010, 0x821DE140, 0x821DE270};  // its scripts' wait functions
constexpr SIZE_T kFiberStack = 1u << 20;  // committed, as the game code has no stack probes

struct Script {
    void* fiber = nullptr;
    PPCContext* ctx = nullptr;
    uint8_t* base = nullptr;
    bool ended = false;
};

// by guest address, all on the main thread
std::unordered_map<uint32_t, Script> g_scripts;
bool g_in_script = false;
void* g_runner = nullptr;
unsigned g_float_control = 0;

void SwitchTo(void* fiber) {
    g_float_control = _mm_getcsr();
    SwitchToFiber(fiber);
    _mm_setcsr(g_float_control);
}

void CALLBACK ScriptMain(void* param) {
    Script& script = *static_cast<Script*>(param);
    _mm_setcsr(g_float_control);
    GUEST_ORIG(Game_RunScript)(*script.ctx, script.base);
    script.ended = true;
    SwitchTo(g_runner);
}

void FreeFiber(Script& script) {
    if (script.fiber) DeleteFiber(script.fiber);
    script.fiber = nullptr;
}

// returns once the script ended, a wait goes to the runner's setjmp
void TakeTurn(Script& script, PPCContext& ctx, uint8_t* base) {
    g_in_script = true;
    SwitchTo(script.fiber);
    g_in_script = false;
    if (!script.ended) GUEST(Crt_LongJmp)(ctx, base);
    FreeFiber(script);
}

struct LeftFrame {
    DWORD64 module;
    DWORD64 function;
};

// steps out of one host frame
LeftFrame LeaveFrame(CONTEXT& frame) {
    DWORD64 module = 0;
    RUNTIME_FUNCTION* function = RtlLookupFunctionEntry(frame.Rip, &module, nullptr);
    void* handler = nullptr;
    DWORD64 establisher = 0;
    RtlVirtualUnwind(UNW_FLAG_NHANDLER, module, frame.Rip, function, &frame, &handler, &establisher, nullptr);
    return {module, module + function->BeginAddress};
}

// a level's wait function is the first frame outside the engine, multiplayer's scripts are part of the engine
bool IsWaitFunction(const LeftFrame& left) {
    if (cod3::kMultiplayer) {
        return std::any_of(std::begin(kMultiplayerWaits), std::end(kMultiplayerWaits), [&](uint32_t wait) {
            return left.function == reinterpret_cast<DWORD64>(dispatch::Find(wait));
        });
    }
    static const DWORD64 kExe = reinterpret_cast<DWORD64>(GetModuleHandleW(nullptr));
    static const DWORD64 kEngine = reinterpret_cast<DWORD64>(GetModuleHandleW(L"CoD3.dll"));
    return left.module != kExe && left.module != kEngine;
}

// goes on after the script's call to its wait function, which never returns
[[noreturn]] void ReturnToScript() {
    CONTEXT frame;
    RtlCaptureContext(&frame);
    while (!IsWaitFunction(LeaveFrame(frame))) {
    }
    RtlRestoreContext(&frame, nullptr);
    __builtin_unreachable();
}

}  // namespace

// a script's first turn, called by the runner on the script's part of the stack
PPC_FUNC(GUEST(Game_RunScript)) {
    if (!g_runner) g_runner = ConvertThreadToFiberEx(nullptr, FIBER_FLAG_FLOAT_SWITCH);
    Script& script = g_scripts[kernel::R32(kCurrentScript)];
    FreeFiber(script);  // a killed script's, whose memory this one took
    script = {nullptr, &ctx, base};
    script.fiber = CreateFiberEx(kFiberStack, kFiberStack, FIBER_FLAG_FLOAT_SWITCH, ScriptMain, &script);
    TakeTurn(script, ctx, base);
}

// the runner's jump into a waiting script, its stack and registers back in place; on true the runner goes on as after
// the first turn
bool ResumeScript(PPCContext& ctx, uint8_t* base) {
    TakeTurn(g_scripts.at(kernel::R32(kCurrentScript)), ctx, base);
    return true;
}

// the CRT's longjmp, before it changes anything
void WaitInScript(PPCContext& ctx, uint8_t*) {
    if (!g_in_script || uint32_t(ctx.r[3]) != kRunnerJump) return;
    SwitchTo(g_runner);
    ReturnToScript();
}
