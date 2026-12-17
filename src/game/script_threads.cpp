// The level scripts' threads, run in turns by 824A6150. To wait, a script has the game copy its guest stack away and
// longjmps to the runner, which later copies the stack back and jumps into the middle of the script's code. Host
// frames can't be copied, so each script gets a fiber, where its frames stay while it waits.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <xmmintrin.h>

#include <unordered_map>

#include "xdk/hle.h"

PPC_EXTERN_FUNC(__imp__sub_823C0B98);
PPC_EXTERN_FUNC(sub_8234EEC0);

namespace {

constexpr uint32_t kRunnerJump = 0x829EB1C0;     // the runner's jmp_buf, where every wait and kill ends
constexpr uint32_t kCurrentScript = 0x82A9097C;  // the script thread whose turn it is
constexpr SIZE_T kFiberStack = 1u << 20;         // committed, as the game code has no stack probes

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
    __imp__sub_823C0B98(*script.ctx, script.base);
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
    if (!script.ended) sub_8234EEC0(ctx, base);
    FreeFiber(script);
}

// steps out of one host frame and gives the module it belongs to
DWORD64 LeaveFrame(CONTEXT& frame) {
    DWORD64 module = 0;
    RUNTIME_FUNCTION* function = RtlLookupFunctionEntry(frame.Rip, &module, nullptr);
    void* handler = nullptr;
    DWORD64 establisher = 0;
    RtlVirtualUnwind(UNW_FLAG_NHANDLER, module, frame.Rip, function, &frame, &handler, &establisher, nullptr);
    return module;
}

// goes on after the level's call to its wait function, the first frame outside the engine, which never returns
[[noreturn]] void ReturnToLevel() {
    static const DWORD64 kExe = reinterpret_cast<DWORD64>(GetModuleHandleW(nullptr));
    static const DWORD64 kEngine = reinterpret_cast<DWORD64>(GetModuleHandleW(L"CallofDuty3.dll"));
    CONTEXT frame;
    RtlCaptureContext(&frame);
    DWORD64 left = kExe;
    while (left == kExe || left == kEngine) left = LeaveFrame(frame);
    RtlRestoreContext(&frame, nullptr);
    __builtin_unreachable();
}

}  // namespace

// a script's first turn, called by the runner on the script's part of the stack
PPC_FUNC(sub_823C0B98) {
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
    ReturnToLevel();
}
