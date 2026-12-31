// resetlog.cpp - see ../shared/ef/resetlog.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstring>

#include "../shared/ef/resetlog.h"
#include "../Nioh3EngineFix/src/patcher.h"
#include "../shared/gamerva.h"
#include "../shared/pattern_skip.h"

extern "C" uint64_t rs_target;

// ---- GitHub #215/#216 RS: display-reset result (caveRs, pmode.asm) ----------------------------------------------
// DisplaySettingsWatcher 1350210 runs DisplayResetRebuildSwapchain 226D140 (FG / resolution / display-mode / HDR / window
// size change) on the [App]Game thread and ignores its bool: RecreateSwapchainDevice 2EEA690 tears the device down first
// (stream GfxDevice+3C30.. zeroed, swapchain +4278 released) and a failure after that leaves it so; the next
// RenderFrameBegin then faults (Nioh3+4A5335 null swapchain, Nioh3+2526D1 null stream). Logged here, on the game thread,
// before that frame, so the line reaches the log and the crash report. Measurement only.
namespace resetlog {

Settings set;

namespace {

uint8_t* g_base = nullptr;  // Nioh3.exe
size_t (*g_removedText)(char* out, size_t cap) = nullptr;  // InstallCtx::gpuRemovedText
struct RsDevState { uintptr_t dev = 0, sc = 0, stream = 0; int fg = -1, vs = -1; };
RsDevState RsReadState() {
    RsDevState s;
    __try {
        const uint32_t g = Grva(0x45BA588), fg = Grva(0x45BB008), vs = Grva(0x45BAF3C);
        if (g) s.dev = *reinterpret_cast<const volatile uintptr_t*>(g_base + g);
        if (s.dev) {
            s.sc = *reinterpret_cast<const volatile uintptr_t*>(s.dev + 0x4278);      // IDXGISwapChain3*
            s.stream = *reinterpret_cast<const volatile uintptr_t*>(s.dev + 0x3C30);  // command stream base
        }
        if (fg) s.fg = *reinterpret_cast<const volatile int*>(g_base + fg);  // FRAME_GENERATION slot
        if (vs) s.vs = *reinterpret_cast<const volatile int*>(g_base + vs);  // VSYNC slot
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return s;
}
volatile LONG g_rsCalls = 0, g_rsFails = 0;

void Load(const ef::LoadCtx& c) { set.rsLog = c.num(L"Debug", L"ResetLog", set.rsLog); }

// ---- GitHub #215/#216 RS: the display-settings watcher ignores DisplayResetRebuildSwapchain's result, so a failed
// swapchain/device recreate leaves the device torn down and the next RenderFrameBegin faults. caveRs calls the original
// unchanged and logs the result (RsNote). Measurement only: no frame gate, no retry.
void Install(const ef::InstallCtx& c) {
    g_base = c.base;
    g_removedText = c.gpuRemovedText;
    if (c.on("RS", [&]() {
            patcher::Item* it = c.item("RS1");
            if (!it || !it->addr) return false;
            const uintptr_t t = ef::Callee(it->addr);
            if (t != it->expect) {
                c.log("RS: reset call target differs from DisplayResetRebuildSwapchain (226D140 on v2.02; found by pattern on other builds) - not installed");
                PSkip_Off("EngineFix", "RS reset log", "RS");
                return false;
            }
            rs_target = t;
            return true;
        }))
        c.log("RS: display reset result log installed (DisplaySettingsWatcher -> 226D140; grep RESET)");
}

}  // namespace

const ef::Feature kRS = {"RS", &Load, &Install};

}  // namespace resetlog

extern "C" void RsNote(uint32_t result) {
    using namespace resetlog;
    const LONG n = InterlockedIncrement(&g_rsCalls);
    const RsDevState s = RsReadState();
    if (result & 0xFF) {
        if (n <= 100)
            N3EngineFix_Log("RESET: swapchain recreate result ok (%ld) - swapchain %p, stream %p, FRAME_GENERATION %d, VSYNC %d", n,
                (void*)s.sc, (void*)s.stream, s.fg, s.vs);
        return;
    }
    const LONG f = InterlockedIncrement(&g_rsFails);
    if (f > 20) return;
    char why[512] = {};
    if (g_removedText) g_removedText(why, sizeof why);  // GitHub #215/#216: GetDeviceRemovedReason
    for (size_t k = strlen(why); k && (why[k - 1] == 10 || why[k - 1] == 13); --k) why[k - 1] = 0;  // drop the trailing newline
    N3EngineFix_Log("RESET: swapchain recreate result FAIL (%ld, failure %ld) - the game ignores it: device %p left with swapchain %p, "
        "stream %p (null = torn down; the next frame faults), FRAME_GENERATION %d, VSYNC %d; %s",
        n, f, (void*)s.dev, (void*)s.sc, (void*)s.stream, s.fg, s.vs, why[0] ? why : "GetDeviceRemovedReason n/a");
}
