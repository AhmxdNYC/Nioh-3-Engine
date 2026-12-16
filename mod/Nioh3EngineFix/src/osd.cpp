#include <atomic>
#include "gamerva.h"
// osd.cpp - in-game overlay for Nioh3EngineFix (see osd.h and notes\osd-design.md).
//
// How it works
//   1. A background thread waits until the engine runs frames (known build: frame counter G+0x610 advancing), then
//      creates a throw-away D3D12 device/queue/swapchain on a hidden window with the SYSTEM d3d12.dll / dxgi.dll
//      (Windows: the real DXGI; Proton: DXVK's dxgi + vkd3d-proton) to learn the swapchain class's vtable, releases
//      it again, and swaps vtable slots 8 (Present), 22 (Present1) and 38 (SetColorSpace1) for our hooks.
//      Every swapchain of that class shares the vtable, so the hook sees the game's bottom-most Present: with FSR
//      frame generation that is the FidelityFX presenter thread presenting real AND generated frames; without it,
//      the engine's present thread. Steam overlay / RTSS inline hooks stay in the chain (we call the original).
//   2. In the hook (outermost call only, never for DXGI_PRESENT_TEST) we count presents, sample the engine, and draw:
//      the swapchain's own queue (IDXGISwapChain::GetDevice(ID3D12CommandQueue)), one command list from a ring of 4
//      allocators, back buffer PRESENT -> RENDER_TARGET -> PRESENT, one instanced draw of glyph quads (font in a
//      constant buffer, shaders precompiled DXBC), ExecuteCommandLists + Signal, then the original Present.
//      No back-buffer reference is kept between frames, so the game's ResizeBuffers is never blocked.
//   3. Fail-safe: every call is checked; any failure disables drawing (the hook keeps passing through) and logs why.
//      Drawing runs under SEH. A busy lock or an unfinished GPU slot skips the overlay for that frame - never blocks.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "patch_defaults.h"
#include <d3d12.h>
#include <dxgi1_4.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include <intrin.h>
#pragma intrinsic(_ReturnAddress)
#include "gimerge.h"
#include "vtdisk.h"
#include "loop_breaker.h"
#include "gpuopt.h"
#include "devremoved.h"
#include "gpuprof.h"
#include "fgstamp.h"
#include "menu.h"
#include "padlat.h"
#include "pmode.h"
#include "upmirror.h"
#include "scenemirror.h"
#include "cbvstage.h"
#include "hitchlog.h"
#include "perfsnap.h"
#include "osd.h"
#include "crashreport.h"
#include "dxgidiag.h"
#include "psoswap.h"
#include "tilestats.h"
#include "samelook.h"
#include "dsubcount.h"
#include "livectl.h"
#include "osd_font.h"
#include "../../shared/osd_stroke_data.h"
#include "padviz.h"
#include "fwarp.h"
#include "inputhist_draw.h"
#include "osd_shaders.h"
#include "padviz_atlas_data.h"
#include "padviz_png.h"
#include "presenter_role.h"
#include "fgrates.h"
#include "../../shared/pattern_skip.h"  // #169438: report line when an unknown build turns a feature off

// diagnostics exported by caves.asm (VRR). vrr_scale stays 1.0 when the VRR group is not installed.
extern "C" {
extern float vrr_scale;
extern uint32_t vrr_fpsOut;
extern uint32_t vrr_tier;
extern uint32_t vrr_floorOn, vrr_floorEnters;
extern uint32_t vrr_ovrFrames, vrr_ovrVal, vrr_teFrames, vrr_clampFrames, vrr_teArm;  // GH #155, written by caveFps
extern uint64_t vrr_clampLostNs;  // Tier120Floor (GitHub #98), written by the VRR cave
void GovTraceTick();  // dllmain.cpp, [VRR] GovTrace (GitHub #98)
extern uint32_t vrr_capCur;
}

namespace osd {
namespace {

// ---- engine addresses (Nioh 3 Steam v2.02 only; see notes\frame-timing.md, notes\settings.md) -----------------------
constexpr uint32_t kRvaFrameMgrPtr = 0x4759910;  // G = [base+4759910]
// G+610: +1 per game-update TICK (`add [rdi+610h],r12d` at 233B73, the end of the update tick 2338B0 called from 45A54;
// skipped while G+646h is 0). It is not tied to Present: when the render side presents fewer frames than the game
// updates (seen on the Ally: 54.6 ticks/s vs 35.8 presents/s with FG off), ticks > frames. So the counter shows the
// presented (rendered) rate as FPS and the tick rate only as a secondary "game Hz" when they differ.
constexpr uint32_t kOffFrameCounter = 0x618;
constexpr uint32_t kOffFpsForDt = 0x61C;         // G+61C: fps used for dt this frame (DLC2 +8)
constexpr uint32_t kRvaRenFps = 0x45BAF54;       // REN_FPS index -> {30,60,120}
constexpr uint32_t kRvaDynamicFps = 0x45BAF58;   // DYNAMIC_FPS 0 = OFF, 1 = ON
constexpr uint32_t kRvaFrameGen = 0x45BB008;     // FRAME_GENERATION 0 OFF, 1 DLSS, 2 FSR, 3 XeSS
constexpr uint32_t kRvaUpscaler = 0x45BAFF8;     // RESOLUTION_SCALING 0 OFF, 1 DLSS, 2 FSR, 3 XESS

// ---- DXGI vtable slots (IDXGISwapChain4 single-inheritance layout) -------------------------------------------------
constexpr int kSlotPresent = 8, kSlotPresent1 = 22, kSlotSetColorSpace1 = 38;

constexpr int kRing = 4;          // command allocators / instance regions in flight
constexpr int kMaxInst = 32768;   // quads per frame (counter + popup + pad/input history + mod menu); the input history's AA
                                  // stroke glyphs / arrows / face rings are 1 px DrawRect runs (thousands of quads per frame)
constexpr int kMenuReserve = 8192;  // quads kept free for the mod menu group (drawn last): earlier groups stop at kMaxInst - this
constexpr UINT kInstBytes = 40;   // float4 rect + uint glyph + uint color + float4 uv (sprites)
constexpr UINT kFontCb = 9216;    // 95 float4 ranges + 481 float4 segments
constexpr UINT kSlotBytes = kMaxInst * kInstBytes;
constexpr uint32_t kSolid = 0xFFFF;
constexpr uint32_t kSprite = 0xFFFE;  // controller-display atlas quad (padviz.h)
static_assert(sizeof(n3_osd_strokes) <= kFontCb, "font does not fit the constant buffer");

using LogFn = void (*)(const char*, ...);
LogFn g_log = nullptr;
#define OLOG(...)                                \
    do {                                         \
        if (g_log) g_log("OSD: " __VA_ARGS__);   \
    } while (0)

using Settings = OverlaySettings;  // osd.h (shared with the mod menu)

struct Info {
    std::string version, wine, skippedNames;
    uint8_t* base = nullptr;
    bool known = false, vrr = false;
    int applied = 0, skipped = 0;
    State l1 = State::Off, f1 = State::Off;
};

Settings g_cfg;
Info g_info;
LARGE_INTEGER g_freq{};
// #174105 (human #174102 '1 tiny flicker every bit of time'): per displayed frame on the FG presenter path, whether the
// overlay went in. Counted lock-free, logged with the 30 s stats line.
volatile LONG64 g_fgPresN = 0;      // presenter presents that took the FG overlay path
volatile LONG64 g_fgDrawnN = 0;     // ... overlay drawn
volatile LONG64 g_fgMissDraw = 0;   // ... DrawFrame returned false (no quads, fence 50 ms, ctx failure)
volatile LONG64 g_fgMissCtx = 0;    // ... no FG context (waiting for the queue, dead, rebuild)
volatile LONG64 g_fgLockWaits = 0;  // presenter found the tick lock held: before #174105 this frame lost the overlay
volatile LONG64 g_fgLockWaitUs = 0, g_fgLockWaitMaxUs = 0;

// ---- hooks ----------------------------------------------------------------------------------------------------------
using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using Present1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
using SetCs1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain3*, DXGI_COLOR_SPACE_TYPE);
PresentFn g_origPresent = nullptr;
Present1Fn g_origPresent1 = nullptr;
// GitHub #38: real DXGI Present/Present1 read from dxgi.dll on disk (vtdisk.h). Another overlay that hooks the same vtable slot
// before and again after us makes Present call itself through both hooks until the stack overflows (framepacer.dll).
// No legitimate chain nests 8 presents on one thread, so at that depth the call goes straight to DXGI.
PresentFn g_realPresent = nullptr;
Present1Fn g_realPresent1 = nullptr;
constexpr int kPresentLoopDepth = 8;
volatile LONG g_presentLoopLogged = 0;
SetCs1Fn g_origSetCs1 = nullptr;
SetCs1Fn g_realSetCs1 = nullptr;           // GitHub #100: DXGI SetColorSpace1 read from disk (loop breaker)
volatile LONG g_csLoopLogged = 0;
volatile LONG g_csSkipLogged = 0, g_presentSkipLogged = 0;  // GitHub #138
thread_local int t_csDepth = 0;
// Fallback queue source: some swapchain proxies (Streamline's sl.interposer on DXVK/vkd3d-proton under Proton) refuse
// IDXGISwapChain::GetDevice(ID3D12CommandQueue). Then the presenting queue is taken from the game's own submissions:
// the last DIRECT queue that called ExecuteCommandLists on the presenting thread (else on any thread). Pointers only,
// no references - BuildCtx AddRefs the one it picks, right after it submitted (it is alive then).
using EclFn = void(STDMETHODCALLTYPE*)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);
constexpr int kSlotExecuteCommandLists = 10;
EclFn g_origEcl = nullptr;
thread_local ID3D12CommandQueue* t_lastQ = nullptr;        // last queue seen on this thread (any type)
thread_local ID3D12CommandQueue* t_lastDirectQ = nullptr;  // last DIRECT queue that submitted on this thread
ID3D12CommandQueue* volatile g_lastDirectQ = nullptr;
// GH #215/#216: queue captures are raw pointers, so a capture older than a swapchain change can name a queue that belonged
// to the old chain's setup. Frame generation FSR -> Off: the presenting thread's last DIRECT queue was FSR's frame-gen queue
// (76CB1A20); with FG off that thread submits nothing, so the capture stayed, the overlay built its context on that retired
// queue and the device was removed 50 ms later (887A002B ACCESS_DENIED, #181963; no crash with the Present hook off,
// #182686). Every capture is stamped with this epoch; a presenting-swapchain change bumps it, and only queues the game
// submitted on (or waited on) AFTER the change are used again. The game submits every frame, so the wait is a frame or two.
volatile LONG g_qEpoch = 1;
// GH #215: game submissions so far (any queue type; lost increments under a race are harmless). A wait for a fresh queue
// counts only presents during which the game submitted: a loading hitch (10.8 s at the FG start, gh215q 02:26:05) has
// the FSR presenter repeating frames with no game work, which used up the 600-present budget before the game resumed.
volatile LONG g_gameSubmits = 0;
thread_local LONG t_lastDirectEpoch = 0;
volatile LONG g_lastDirectEpoch = 0;
thread_local LONG t_lastWaitEpoch = 0;
thread_local LONG t_lastQEpoch = 0;
LONG QEpoch() { return *(volatile LONG*)&g_qEpoch; }
// this thread's last DIRECT queue, only when it submitted on it since the last swapchain change
ID3D12CommandQueue* ThreadDirectQ() { return t_lastDirectEpoch == QEpoch() ? t_lastDirectQ : nullptr; }
// any game thread's last DIRECT queue, same rule (epoch read first: the queue was stored before its epoch)
ID3D12CommandQueue* AnyDirectQ() {
    const LONG e = InterlockedCompareExchange(&g_lastDirectEpoch, 0, 0);
    return e == QEpoch() ? g_lastDirectQ : nullptr;
}
// [Debug] OsdAnyThreadQueue = 1 (test only): any thread's DIRECT queue, never re-checked. That is the FG-on
// device-removed bug. Default 0 still uses another thread's game queue when THIS thread is not the FSR presenter.
bool g_anyThreadQueue = false;
thread_local int t_depth = 0;
volatile LONG g_disabled = 0;
volatile LONG g_colorSpace = DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
SRWLOCK g_lock = SRWLOCK_INIT;

// ---- small helpers --------------------------------------------------------------------------------------------------
int64_t Qpc() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}
double Secs(int64_t ticks) { return (double)ticks / (double)g_freq.QuadPart; }

template <class T>
bool Rd(const void* p, T& out) {
    if (!p) return false;
    __try {
        out = *static_cast<const volatile T*>(p);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uint8_t* EngineG() {
    if (!g_info.known || !g_info.base) return nullptr;
    uint64_t g = 0;
    if (!Rd(g_info.base + Grva(kRvaFrameMgrPtr), g) || g < 0x10000) return nullptr;
    return reinterpret_cast<uint8_t*>((uintptr_t)g);
}

int ReadCfg(uint32_t rva) {
    int v = -1;
    if (g_info.known && g_info.base) Rd(g_info.base + Grva(rva), v);
    return v;
}

std::string ModuleOf(const void* p) {
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)p, &m))
        return "?";
    wchar_t w[MAX_PATH] = {};
    GetModuleFileNameW(m, w, MAX_PATH);
    char a[MAX_PATH * 2] = {};
    WideCharToMultiByte(CP_UTF8, 0, w, -1, a, (int)sizeof(a), nullptr, nullptr);
    char buf[MAX_PATH * 2 + 32];
    snprintf(buf, sizeof(buf), "%s+%llX", a, (unsigned long long)((const uint8_t*)p - (const uint8_t*)m));
    return buf;
}

std::string ThreadName() {
    using GetDescFn = HRESULT(WINAPI*)(HANDLE, PWSTR*);
    static GetDescFn fn = []() -> GetDescFn {
        HMODULE k = GetModuleHandleW(L"kernelbase.dll");
        if (!k) k = GetModuleHandleW(L"kernel32.dll");
        return k ? reinterpret_cast<GetDescFn>(GetProcAddress(k, "GetThreadDescription")) : nullptr;
    }();
    std::string out;
    PWSTR w = nullptr;
    if (fn && SUCCEEDED(fn(GetCurrentThread(), &w)) && w) {
        char a[256] = {};
        WideCharToMultiByte(CP_UTF8, 0, w, -1, a, (int)sizeof(a), nullptr, nullptr);
        out = a;
        LocalFree(w);
    }
    return out;
}

const char* StateStr(State s) {
    switch (s) {
        case State::On: return "on";
        case State::WineSkipped: return "off (Wine)";
        case State::Failed: return "failed";
        default: return "off";
    }
}

// ---- statistics (all touched under g_lock from the present hook) ---------------------------------------------------
// Presents per swapchain, counted for EVERY hooked outermost Present (any thread, before the overlay lock). With FSR
// frame generation behind Streamline's interposer two swapchain objects present through the same vtable: the game
// thread presents its rendered frames to the FG proxy chain (our drawing chain), the "AMD FSR Presenter Thread" presents
// rendered + generated frames to the inner chain. Displayed fps = the busiest chain; rendered fps = the quietest active
// chain when two are active.
struct ScCount {
    IDXGISwapChain* volatile sc;
    volatile LONG64 n;
    volatile LONG64 last;
};
ScCount g_sc[4] = {};
void (*volatile g_rateSink)(double, double) = nullptr;  // TG governor (dllmain), set before Start
volatile DWORD g_fsrTid = 0;          // the FidelityFX presenter thread (by name), 0 = never seen
volatile LONG64 g_lastFsrPresent = 0;
volatile LONG g_fsrSeen = 0;
volatile LONG64 g_nGame = 0, g_nFsr = 0;  // presents per THREAD role (1.7.13): the game/render thread vs the FSR presenter thread
thread_local int t_isFsr = 0;        // this thread is the FidelityFX presenter (set by NotePresentThread)
thread_local int t_named = 0;        // this thread's presents were looked at (name logged / FSR presenter checked)
thread_local int t_foreign = 0;      // GH #133/#134: this thread presents but runs no game code (DLSS-G pacer etc.)

// GH #133/#134: walk this thread's stack once. A frame-generation pacer (DLSS-G "nv.sl.dlss_g.thread.pacer", whose name
// can still be empty on its first Present) never runs Nioh3.exe code; the game's own present always does.
presenter_role::Role PresentThreadRole() {
    auto range = [](HMODULE m) {
        presenter_role::Range r;
        if (!m) return r;
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(m);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const uint8_t*>(m) + dos->e_lfanew);
        r.lo = (uintptr_t)m;
        r.hi = r.lo + nt->OptionalHeader.SizeOfImage;
        return r;
    };
    const presenter_role::Range exe = range(GetModuleHandleW(nullptr));
    const presenter_role::Range start[2] = {range(GetModuleHandleW(L"ntdll.dll")), range(GetModuleHandleW(L"kernel32.dll"))};
    uintptr_t frames[248];
    int n = 0;
    while (n + 62 <= 248) {  // chunks of 62 (the documented per-call limit on old systems)
        const USHORT got = RtlCaptureStackBackTrace((DWORD)n, 62, reinterpret_cast<PVOID*>(frames + n), nullptr);
        n += got;
        if (got < 62) break;
    }
    if (n >= 248) return presenter_role::Unknown;  // deeper than we looked: the last frame is not the thread start
    return presenter_role::Classify(frames, n, exe, start, 2);
}
presenter_role::Role PresentThreadRoleSafe() {  // no C++ objects here: __try needs a function without unwinding
    __try {
        return PresentThreadRole();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return presenter_role::Unknown;
    }
}

void CountPresent(IDXGISwapChain* sc, int64_t now) {
    for (ScCount& e : g_sc)
        if (e.sc == sc) {
            InterlockedIncrement64(&e.n);
            e.last = now;
            return;
        }
    for (ScCount& e : g_sc) {  // a free slot, or one whose chain went quiet (> 2 s)
        IDXGISwapChain* cur = e.sc;
        if (cur && Secs(now - e.last) <= 2.0) continue;
        if (InterlockedCompareExchangePointer(reinterpret_cast<PVOID volatile*>(&e.sc), sc, cur) == cur) {
            e.n = 1;
            e.last = now;
            return;
        }
    }
}

volatile DWORD g_gamePresentTid = 0;  // 1.7.58: the thread that presents the game's real frames (thrsched RTP / TSTATE)

void NotePresentThread(int64_t now) {
    const DWORD tid = GetCurrentThreadId();
    if (tid == g_fsrTid) g_lastFsrPresent = now;
    if (t_named) {
        if (!t_isFsr) g_gamePresentTid = tid;
        InterlockedIncrement64(t_isFsr ? &g_nFsr : &g_nGame);
        return;
    }
    t_named = 1;
    std::string name = ThreadName();
    if (name.find("FSR") != std::string::npos || name.find("FrameInterpolation") != std::string::npos) {
        g_fsrTid = tid;
        g_lastFsrPresent = now;
        InterlockedExchange(&g_fsrSeen, 1);
        t_isFsr = 1;
    }
    const presenter_role::Role role = PresentThreadRoleSafe();
    t_foreign = !t_isFsr && role == presenter_role::Foreign;
    if (!t_isFsr) g_gamePresentTid = tid;
    InterlockedIncrement64(t_isFsr ? &g_nFsr : &g_nGame);
    OLOG("Present called from thread %lu \"%s\"%s", tid, name.c_str(),
         t_foreign ? " - no game code on its stack (frame-generation presenter): the overlay will not draw on the game queue from it"
                   : role == presenter_role::Game ? "" : " (stack role unknown)");
}

// #154769 FG proxy chain (Ally/Proton): with FSR frame generation the game's present thread (1A82298) calls Present on
// its own swapchain [GfxDevice+7730h] (1A822B8), which is then the FidelityFX FG proxy (statically linked in Nioh3.exe).
// Under Proton that proxy's Present never reaches our bottom hook: only the "AMD FSR Presenter Thread" does, with real +
// generated frames from one call site, so the game thread reads 0/s and the tick rate stood in for "rendered" (60 ticks
// at a 60 cap vs 31 real frames -> ratio 1.03 -> "paused"). We count the proxy's Present calls instead (counting thunk,
// arguments untouched). Probed only while the presenter runs and the game thread's presents do not reach the bottom
// hook, so the PC's thread mode (game thread counted below the proxy) is never changed.
constexpr uint32_t kRvaGfxDevice = 0x45BA588;  // g_GfxDevice (pmode.cpp)
constexpr uint32_t kOffGameSwapchain = 0x7730;  // [dev+7730h] = the swapchain the present thread presents (1A822B8)
volatile LONG64 g_nProxy = 0;
using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
PresentFn volatile g_origProxyPresent = nullptr;
void** volatile g_proxyVt = nullptr;  // the proxy vtable whose Present slot we patched
bool g_proxyModeLogged = false;
HRESULT STDMETHODCALLTYPE HkPresent(IDXGISwapChain* sc, UINT sync, UINT flags);
// #172664: with FSR frame generation running, the bottom swapchain is presented only by the "AMD FSR Presenter Thread",
// which has no DIRECT queue of its own; drawing there would submit on the game's queue from the FSR thread (the original
// crash), so OnPresent refused it - and the frame tick (menu input, PauseDetect, stats) sat behind that refusal, leaving
// menu_pause stuck at 1 and the mod menu dead in the field. The game thread still calls the FG proxy's Present once per
// REAL frame, after submitting that frame on its own DIRECT queue (ExecuteCommandLists on the same thread). That call is
// the overlay's present site while the proxy is hooked: same thread and queue as with frame generation off, and the proxy's
// back buffer (FidelityFX replacement buffer) is drawn before the proxy hands it to the presenter. The bottom present
// nested inside it (FG paused/off) or coming from the presenter thread then only counts.
thread_local int t_inProxy = 0;       // this thread is inside the FG proxy's Present
thread_local int t_inProxyCall = 0;   // OnPresent runs for the FG proxy's present (before the original is called)
thread_local int t_proxyTicked = 0;   // ... and that Present ran the overlay frame tick
volatile LONG64 g_proxyTickAt = 0;    // last QPC the proxy present ran the overlay frame tick
HRESULT STDMETHODCALLTYPE HkProxyPresent(IDXGISwapChain* sc, UINT sync, UINT flags);  // defined after Hooked
// #172772: the FG proxy's game queue. The proxy's Present makes the game queue wait for the presenter's composite
// (ID3D12CommandQueue::Wait, its first queue call) and signals it once the frame is handed over; the presenter copies the
// back buffer only after that signal. Pixels submitted on any other queue are not ordered with that copy: on Main PC the
// overlay's captured queue (last DIRECT queue of the present thread) was not the proxy's game queue, and the menu drawn
// into the proxy back buffer never reached the screen (0/10 shots). The first Wait made inside the proxy's Present
// names that queue; the overlay submits on it from the next frame on (same device checked).
using QueueWaitFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12CommandQueue*, ID3D12Fence*, UINT64);
constexpr int kSlotQueueWait = 15;
QueueWaitFn g_origQueueWait = nullptr;
SRWLOCK g_proxyQLock = SRWLOCK_INIT;
ID3D12CommandQueue* g_proxyQ = nullptr;  // AddRef'd: the queue the FG proxy's Present waits on / signals
thread_local int t_proxyWaitSeen = 0;
void NoteProxyQueue(ID3D12CommandQueue* q);
thread_local ID3D12CommandQueue* t_lastWaitQ = nullptr;  // #173519: last queue this thread made Wait (raw, compare only)
HRESULT STDMETHODCALLTYPE HkQueueWait(ID3D12CommandQueue* q, ID3D12Fence* f, UINT64 v) {
    t_lastWaitQ = q;
    t_lastWaitEpoch = QEpoch();
    if (t_inProxy && !t_proxyWaitSeen) {
        t_proxyWaitSeen = 1;
        NoteProxyQueue(q);
    }
    return g_origQueueWait(q, f, v);
}
// AddRef'd FG proxy game queue on the overlay's device, or nullptr
ID3D12CommandQueue* ProxyQueueFor(ID3D12Device* dev);
bool PatchSlot(void** slot, void* hook, void** orig, const char* name);

void ProbeProxy() {
    static void* lastSc = nullptr;
    static bool otherLogged = false;
    uintptr_t dev = 0;
    void* sc = nullptr;
    void** vt = nullptr;
    void* present = nullptr;
    if (!g_info.known || !g_info.base || !Rd(g_info.base + Grva(kRvaGfxDevice), dev) || dev < 0x10000) return;
    if (!Rd(reinterpret_cast<const uint8_t*>(dev) + kOffGameSwapchain, sc) || !sc || sc == lastSc) return;
    lastSc = sc;
    if (!Rd(sc, vt) || !vt || !Rd(vt + kSlotPresent, present) || !present) return;
    if (present == reinterpret_cast<void*>(&HkPresent) || present == reinterpret_cast<void*>(&HkProxyPresent)) return;
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(vt), &m)) return;  // vtable not in a module image: not a swapchain class
    if (g_proxyVt && g_proxyVt != vt) {
        if (!otherLogged) OLOG("FG proxy: game swapchain %p has another vtable (%s) - only the first proxy class is counted", sc, ModuleOf(vt).c_str());
        otherLogged = true;
        return;
    }
    // PatchSlot publishes the original before the hook, so HkProxyPresent never calls a null original
    if (PatchSlot(vt + kSlotPresent, reinterpret_cast<void*>(&HkProxyPresent),
                  reinterpret_cast<void**>(const_cast<PresentFn*>(&g_origProxyPresent)), "FG proxy Present (#154769)")) {
        g_proxyVt = vt;
        OLOG("FG proxy: game swapchain %p (vtable %s) - its presents count as the rendered frames", sc, ModuleOf(vt).c_str());
    }
}

struct Stats {
    int64_t winStart = 0;
    uint32_t frame0 = 0;
    IDXGISwapChain* snapSc[4] = {};
    LONG64 snapN[4] = {};
    LONG64 snapGame = 0, snapFsr = 0, snapProxy = 0;
    double dtSum = 0;
    int dtN = 0;
    bool haveRates = false, haveReal = false, fgActive = false;
    double realFps = 0, presentFps = 0, tickFps = 0, frameMs = 0, speed = 0, ratio = 0;
    int chains = 0;             // swapchains that presented in the last window
    double gameThreadFps = 0, presenterFps = 0;  // per-thread present rates of the last window
    double proxyFps = 0;                         // FG proxy chain presents/s (#154769)
    int64_t lastLog = 0;
    uint64_t draws = 0, skips = 0;
};
Stats g_st;

// not reset with the swapchain: FG-setting change log and the menu's "switching" window
int g_fgLogged = -2, g_upLogged = -2;
int64_t g_fgSwitchAt = 0;

void SnapCounts(Stats& s) {
    for (int i = 0; i < 4; ++i) {
        s.snapSc[i] = g_sc[i].sc;
        s.snapN[i] = g_sc[i].n;
    }
    s.snapGame = g_nGame;
    s.snapFsr = g_nFsr;
}

void UpdateStats(int64_t now) {
    uint8_t* G = EngineG();
    if (G) {
        int fps = 0;
        if (Rd(G + kOffFpsForDt, fps) && fps > 0 && fps < 100000) {
            g_st.dtSum += (double)vrr_scale / (double)fps;  // game seconds advanced per engine frame
            ++g_st.dtN;
        }
    }
    if (g_st.winStart == 0) {
        g_st.winStart = now;
        SnapCounts(g_st);
        if (G) Rd(G + kOffFrameCounter, g_st.frame0);
        g_st.lastLog = now;
        return;
    }
    const double el = Secs(now - g_st.winStart);
    if (el < 0.5) return;
    uint32_t fr = 0;
    g_st.haveReal = G && Rd(G + kOffFrameCounter, fr);
    g_st.tickFps = g_st.haveReal ? (double)(uint32_t)(fr - g_st.frame0) / el : 0.0;
    g_st.frame0 = fr;
    // per-swapchain present rates over the window (a slot reassigned mid-window is ignored for this window)
    double hi = 0, lo = 0;
    int chains = 0;
    for (int i = 0; i < 4; ++i) {
        IDXGISwapChain* sc = g_sc[i].sc;
        if (!sc || sc != g_st.snapSc[i]) continue;
        const double r = (double)(g_sc[i].n - g_st.snapN[i]) / el;
        if (r < 1.0) continue;
        if (!chains || r > hi) hi = r;
        if (!chains || r < lo) lo = r;
        ++chains;
    }
    // per THREAD (1.7.13): on the PC the FSR presenter presents into the SAME swapchain, so per-chain counting sees one chain.
    // The game/render thread's presents are the real frames, the presenter thread's the displayed ones (real + generated).
    const double gameR = (double)(g_nGame - g_st.snapGame) / el, fsrR = (double)(g_nFsr - g_st.snapFsr) / el;
    SnapCounts(g_st);
    g_st.chains = chains;
    g_st.gameThreadFps = gameR;
    g_st.presenterFps = fsrR;
    const bool presenterNow = g_lastFsrPresent && Secs(now - g_lastFsrPresent) < 1.0;
    if (presenterNow && gameR < 5.0) ProbeProxy();  // #154769: game thread presents to an FG proxy we do not see
    const double proxyR = (double)(g_nProxy - g_st.snapProxy) / el;
    g_st.snapProxy = g_nProxy;
    g_st.proxyFps = proxyR;
    // rendered / displayed / FG running: fgrates.h (thread mode, proxy mode #154769, fallback)
    fgrates::In fin;
    fin.gameR = gameR;
    fin.fsrR = fsrR;
    fin.proxyR = proxyR;
    fin.hi = hi;
    fin.lo = lo;
    fin.chains = chains;
    fin.tickFps = g_st.tickFps;
    fin.presenterRecent = presenterNow;
    fin.wasActive = g_st.fgActive;
    const fgrates::Out fo = fgrates::Pick(fin);
    g_st.realFps = fo.rendered;
    g_st.presentFps = fo.displayed;
    g_st.frameMs = fo.rendered > 0.5 ? 1000.0 / fo.rendered : 0.0;
    g_st.speed = g_st.dtN ? g_st.tickFps * g_st.dtSum / g_st.dtN : 0.0;  // game seconds per real second
    g_st.ratio = fo.ratio;
    g_st.fgActive = fo.active;
    if (fo.mode == fgrates::kProxy && !g_proxyModeLogged) {
        g_proxyModeLogged = true;
        OLOG("FG rates: real frames counted on the FG proxy swapchain (%.1f/s), displayed %.1f/s - the game thread presents "
             "%.1f/s to the bottom chain (#154769)", proxyR, hi, gameR);
    }
    g_st.haveRates = true;
    if (g_rateSink) g_rateSink(g_st.realFps, g_st.tickFps);  // TG governor (dllmain)
    if (g_info.known) {  // the game's FG / upscaler settings: logged at the first window and whenever they change
        const int fg = ReadCfg(kRvaFrameGen), up = ReadCfg(kRvaUpscaler);
        if (fg != g_fgLogged || up != g_upLogged) {
            const char* a = FgTypeName(fg);
            const char* b = FgTypeName(up);
            OLOG("game settings: FRAME_GENERATION %s (%d), RESOLUTION_SCALING %s (%d)%s", a ? a : "?", fg, b ? b : "?", up,
                 g_fgLogged == -2 ? "" : " - changed");
            g_fgLogged = fg;
            g_upLogged = up;
        }
    }
    {   // FG state transitions with the reason
        static int lastState = -1, lastReason = -1;
        const FgStatus fs = FrameGen();
        if (fs.state != lastState || (fs.state == kFgPaused && fs.pauseReason != lastReason)) {
            char txt[96];
            FgStateText(fs, txt, sizeof(txt));
            OLOG("FG state: %s [setting %d, game thread %.1f/s, presenter thread %.1f/s, FG proxy %.1f/s, ratio %.2f, pause reason %d]", txt,
                 fs.setting, g_st.gameThreadFps, g_st.presenterFps, g_st.proxyFps, g_st.ratio, fs.pauseReason);
            lastState = fs.state;
            lastReason = fs.pauseReason;
        }
    }
    GovTraceTick();
    {   // Tier120Floor transitions (GitHub #98): proves the 120 tier ran as the 60 tier below the floor
        static uint32_t lastOn = 0, lastEnters = 0;
        const uint32_t on = *(volatile uint32_t*)&vrr_floorOn, enters = *(volatile uint32_t*)&vrr_floorEnters;
        if (on != lastOn || enters != lastEnters) {
            OLOG("VRR Tier120Floor: %s (entries %u, rendered %.1f fps, game ticks %.1f/s, vrr tier %u cap %u)", on ? "ON - 120 tier runs as the 60 tier" : "off - re-measuring the 120 tier",
                 enters, g_st.realFps, g_st.tickFps, vrr_tier, vrr_capCur);
            lastOn = on;
            lastEnters = enters;
        }
    }
    {   // GH #155: frames the VRR fix left stock because the game overrode the tier (event / time effect), and frames whose
        // interval was clamped to the tier's longest. Stock frames below the fps setting run the game in slow motion.
        static uint32_t lastOvr = 0, lastTe = 0, lastClamp = 0;
        static uint64_t lastLost = 0;
        static int64_t lastLine = 0;
        const uint32_t ovr = *(volatile uint32_t*)&vrr_ovrFrames, te = *(volatile uint32_t*)&vrr_teFrames,
                       cl = *(volatile uint32_t*)&vrr_clampFrames, val = *(volatile uint32_t*)&vrr_ovrVal;
        const uint64_t lost = *(volatile uint64_t*)&vrr_clampLostNs;
        if ((ovr != lastOvr || cl != lastClamp) && (lastLine == 0 || Secs(now - lastLine) >= 1.0)) {
            lastLine = now;
            const uint32_t dOvr = ovr - lastOvr, dTe = te - lastTe, dCl = cl - lastClamp;
            const double lostMs = (double)(lost - lastLost) / 1e6;
            if (dOvr) OLOG("VRR override: %u frames with the game tier override (G620 %u, tier %u)%s, rendered %.1f fps, speed %.2fx", dOvr, val,
                           vrr_tier, dTe ? (dTe == dOvr ? " - kept real-time (TimeEffectArm)" : " - partly kept real-time (TimeEffectArm)")
                                         : " - ran stock (slow motion below the fps setting)",
                           g_st.realFps, g_st.speed);
            if (dCl && lostMs >= 50.0) OLOG("VRR clamp: %u long frames clamped to the tier's minimum fps, %.0f ms of game time lost", dCl, lostMs);
            lastOvr = ovr;
            lastTe = te;
            lastClamp = cl;
            lastLost = lost;
            crashreport::SetStateF("vrr overrides", "override %u (G620 %u, kept %u, arm %u) clamp %u lost %.0f ms", ovr, val, te, vrr_teArm, cl,
                      (double)lost / 1e6);
        }
    }
    g_st.winStart = now;
    g_st.dtSum = 0;
    g_st.dtN = 0;
    if (Secs(now - g_st.lastLog) >= 30.0) {
        g_st.lastLog = now;
        {
            static LONG64 lp = 0, ld = 0, lmd = 0, lmc = 0, lw = 0, lwu = 0;
            const LONG64 p = g_fgPresN, d = g_fgDrawnN, md = g_fgMissDraw, mc = g_fgMissCtx, w = g_fgLockWaits,
                         wu = g_fgLockWaitUs, wmax = InterlockedExchange64(&g_fgLockWaitMaxUs, 0);
            if (p != lp)
                OLOG("FG overlay frames (30 s, #174105): presenter %lld, overlay drawn %lld, missed %lld (draw %lld, no context %lld) | "
                     "tick lock busy %lld (waited, avg %lld us, max %lld us; before #174105 each was a frame without overlay)",
                     p - lp, d - ld, (p - lp) - (d - ld), md - lmd, mc - lmc, w - lw, (w - lw) ? (wu - lwu) / (w - lw) : 0LL, wmax);
            lp = p; ld = d; lmd = md; lmc = mc; lw = w; lwu = wu;
        }
        OLOG("stats: rendered %.1f fps, displayed %.1f fps (x%.2f, FG %s, %d chain(s)%s, threads game %.1f/s presenter %.1f/s, FG proxy %.1f/s), game ticks %.1f/s, speed %.2fx, "
             "vrr tier %u cap %u armed %u, draws %llu, skipped %llu",
             g_st.realFps, g_st.presentFps, g_st.ratio, g_st.fgActive ? "active" : "off", g_st.chains,
             presenterNow ? ", FSR presenter" : "", g_st.gameThreadFps, g_st.presenterFps, g_st.proxyFps, g_st.tickFps, g_st.speed, vrr_tier, vrr_capCur, vrr_fpsOut,
             (unsigned long long)g_st.draws, (unsigned long long)g_st.skips);
    }
}

const char* FgName(int setting) {
    switch (setting) {
        case 1: return "DLSS";
        case 2: return "FSR";
        case 3: return "XeSS";
        default: return nullptr;
    }
}

const char* FgActiveName() {
    if (g_fsrSeen) return "FSR";
    if (const char* n = FgName(ReadCfg(kRvaFrameGen))) return n;
    if (GetModuleHandleW(L"libxess_fg.dll")) return "XeSS";
    if (GetModuleHandleW(L"sl.dlss_g.dll")) return "DLSS";
    return "external";
}

// ---- text layout ----------------------------------------------------------------------------------------------------
struct Inst {
    float x, y, w, h;
    uint32_t glyph, color;
    float u0, v0, u1, v1;
};
static_assert(sizeof(Inst) == kInstBytes, "instance layout");
Inst g_inst[kMaxInst];
int g_n = 0;
int g_cap = kMaxInst;      // AddQuad limit: kMaxInst - kMenuReserve while the groups before the menu are built
int g_nMain = 0;          // quads [0, g_nMain) use the counter scale, [g_nMain, g_n) the menu scale
float g_menuScale = 0;    // text scale of the menu quads (0 = none this frame)
int g_nPad = 0;           // padviz.h controller display: quads [g_nMain, g_nPad) use g_padScale, [g_nPad, g_n) the menu scale
float g_padScale = 0;

// ---- external image layers (C API at the end of this file): finished premultiplied BGRA bitmaps from Nioh3Training (style
// meter, boss fight result card), drawn into the game's own frame so OBS Game Capture / screenshots record them (a separate
// topmost window is not part of the game's swapchain). One textured quad each, under the FPS counter and the mod menu.
constexpr int kLayers = 4;  // 0 style meter, 1 result card, 2 Beyond Infinity trainer (2026-12-15), 3 spare
constexpr int kLayerMax = 4096;   // largest side accepted
constexpr int kLayerStaleMs = 1000;  // a layer the caller stopped refreshing (thread stuck, module gone) is hidden
struct ExtLayer {
    uint8_t* px = nullptr;  // w * h * 4 (caller's image, rows packed); guarded by g_layerLock
    int w = 0, h = 0, cap = 0;
    int x = 0, y = 0, refW = 1, refH = 1;  // top-left in the caller's game-window client pixels, and that client size
    float alpha = 0;
    uint64_t gen = 0, stampMs = 0;
    bool on = false;
};
SRWLOCK g_layerLock = SRWLOCK_INIT;
ExtLayer g_layer[kLayers];
int g_layerInst[kLayers];  // instance index of each layer's quad this frame (-1 = not drawn)
volatile LONG g_layerFail = 0;  // GPU resources for a layer could not be created: the caller keeps its own window

constexpr uint32_t kWhite = 0xFFFFFFFF, kGray = 0xFFB4B4B4, kGreen = 0xFF6CFF6C, kYellow = 0xFF40E6FF,
                   kOrange = 0xFF3C8CFF, kCyan = 0xFFFFE08C, kRed = 0xFF5050FF, kPanel = 0xA0000000;

uint32_t Fade(uint32_t c, float a) {
    uint32_t al = (uint32_t)std::clamp((float)(c >> 24) * a, 0.0f, 255.0f);
    return (c & 0x00FFFFFFu) | (al << 24);
}

struct Seg {
    char t[112];
    uint32_t c;
};
struct Line {
    Seg s[6];
    int n = 0;
    void add(uint32_t c, const char* fmt, ...) {
        if (n >= 6) return;
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(s[n].t, sizeof(s[n].t), fmt, ap);
        va_end(ap);
        s[n++].c = c;
    }
    size_t chars() const {
        size_t k = 0;
        for (int i = 0; i < n; ++i) k += strlen(s[i].t);
        return k;
    }
};

void AddQuad(float x, float y, float w, float h, uint32_t glyph, uint32_t color, float u0 = 0, float v0 = 0, float u1 = 0,
             float v1 = 0) {
    if (g_n >= g_cap) return;
    g_inst[g_n++] = {x, y, w, h, glyph, color, u0, v0, u1, v1};
}

// ---- controller-display atlases (padviz.h): PNG -> premultiplied RGBA + box-filtered mip chain, decoded once per skin on a
// worker thread the first time the display is on with that skin; kept for swapchain rebuilds. ------------------------------
struct PadAtlas {
    padviz_png::Atlas a;
    volatile LONG state = 0;  // 0 not started, 1 decoding, 2 ready, 3 failed
};
PadAtlas g_padAtlas[2];  // [0] Xbox, [1] DualSense (= padviz style)
int g_padSkin = -1;      // skin whose quads are in this frame's pad group (-1 none)

DWORD WINAPI PadAtlasThread(void* arg) {
    const int skin = (int)(intptr_t)arg;
    PadAtlas& A = g_padAtlas[skin];
    const unsigned char* png = skin ? padviz::kAtlasPng_dualsense : padviz::kAtlasPng_xbox;
    const size_t n = skin ? sizeof(padviz::kAtlasPng_dualsense) : sizeof(padviz::kAtlasPng_xbox);
    const ULONGLONG t0 = GetTickCount64();
    LONG result = 3;
    try {
        if (padviz_png::DecodeAtlas(png, n, A.a)) result = 2;
    } catch (...) {
        result = 3;
    }
    OLOG("controller display: %s atlas %s (%dx%d, %d mips, %llu ms)", skin ? "DualSense" : "Xbox", result == 2 ? "decoded" : "FAILED",
         A.a.w, A.a.h, A.a.levels, (unsigned long long)(GetTickCount64() - t0));
    InterlockedExchange(&A.state, result);
    return 0;
}

// true when the atlas of `skin` can be drawn; starts its decode the first time
bool PadAtlasReady(int skin) {
    PadAtlas& A = g_padAtlas[skin];
    if (A.state == 2) return true;
    if (InterlockedCompareExchange(&A.state, 1, 0) == 0) {
        HANDLE t = CreateThread(nullptr, 0, PadAtlasThread, (void*)(intptr_t)skin, 0, nullptr);
        if (t) CloseHandle(t);
        else InterlockedExchange(&A.state, 3);
    }
    return false;
}

float AddText(float x, float y, const char* t, uint32_t color, float sc) {
    for (; *t; ++t) {
        unsigned ch = (unsigned char)*t;
        if (ch < (unsigned)osdfont::kFirst || ch > (unsigned)osdfont::kLast) ch = '?';
        if (ch != ' ')
            AddQuad(x - sc, y - sc, (osdfont::kW + 2) * sc, (osdfont::kH + 2) * sc, ch - osdfont::kFirst, color);
        x += osdfont::kW * sc;
    }
    return x;
}

// draws a block of lines inside a translucent panel; returns the block height
float DrawBlock(const Line* lines, int count, float x, float y, bool alignRight, float sc, float alpha) {
    if (count <= 0) return 0;
    const float pad = 4 * sc, lineH = (osdfont::kH + 2) * sc;
    size_t maxChars = 0;
    for (int i = 0; i < count; ++i) maxChars = std::max(maxChars, lines[i].chars());
    const float w = (float)maxChars * osdfont::kW * sc + 2 * pad, h = count * lineH + 2 * pad - 4 * sc;  // #39008: 2 sc trimmed off the bottom so the box does not cover the game minimap/menu
    if (alignRight) x -= w;
    // same panel colour + gold edge as the mod menu (menu_style kPanelBgSide / kAccent), rounded like it (#38505)
    const float r = PanelRadius(sc);
    DrawRoundRect(x, y, w, h, r, Fade(0x73140F0Cu, alpha));
    for (int i = 0; i < count; ++i) {
        float cx = x + pad;
        for (int k = 0; k < lines[i].n; ++k) cx = AddText(cx, y + pad + i * lineH, lines[i].s[k].t, Fade(lines[i].s[k].c, alpha), sc);
    }
    return h;
}

int64_t g_firstDraw = 0;

// 1.7.56 one-time notice toast (rebar.cpp). The strings are written before the state goes 0 -> 1 (interlocked = barrier).
std::string g_noticeText[4];
int g_noticeLines = 0;
float g_noticeSecs = 25.0f;
volatile LONG g_noticeState = 0;   // 0 none, 1 pending (waits for the startup popup), 2 on screen, 3 done
int64_t g_noticeStart = 0;

float CounterScaleImpl(UINT /*W*/, UINT H) {
    // [Overlay] Scale is the size at 1080p (1.0 = 8x16). Multiply by height/1080 so 1.0 is
    // twice as big at 4K, and 1.5 / 2.0 stay different at 1080p. Not the menu panel scale.
    const float user = std::clamp(g_cfg.scale, 0.5f, 6.0f);
    return user * ((float)H / 1080.0f);
}

// ---- screen fade (bridge 6519/6536): Nioh3EngineFix_Fade(on, ms) ramps a full-screen black quad (alpha 0..255) ----------------------
// Used by Nioh3Training's arena switch: black out, swap behind it, fade in once the new arena has streamed. Drawn first, so the
// counter / menu stay on top. Any thread may call the export; the Present hook reads the ramp.
struct FadeState { float from = 0, to = 0; int64_t t0 = 0; float ms = 1; };
FadeState g_fade;
SRWLOCK g_fadeLock = SRWLOCK_INIT;
volatile LONG g_fadeActive = 0;  // 1 while alpha may be non-zero (fast out for the hook)
float FadeAlphaAt(int64_t now) {  // 0..255
    AcquireSRWLockShared(&g_fadeLock);
    const FadeState f = g_fade;
    ReleaseSRWLockShared(&g_fadeLock);
    const double k = f.ms <= 0 ? 1.0 : std::clamp(Secs(now - f.t0) * 1000.0 / (double)f.ms, 0.0, 1.0);
    return f.from + (f.to - f.from) * (float)k;
}

// #189943 InputHistCache: the input history panel is ~thousands of 1 px AA quads, rebuilt every frame. Its quads depend only on
// the Layout key (inputhist_draw.h), so while the key is unchanged the last frame's quads are copied instead of re-rasterized.
// Same quads, same order, same group; the cap (g_cap) is honoured exactly as AddQuad would. [Perf] InputHistCache = 0: always rebuild.
struct IhCache {
    uint64_t key = 0;
    bool valid = false;
    float ts = 0;
    int n = 0;
    Inst q[kMaxInst];
};
IhCache g_ihCache;
std::atomic<uint64_t> g_ihHits{0}, g_ihMisses{0};
float InputHistEmit(const inputhist_draw::Layout& L, int skin) {
    IhCache& c = g_ihCache;
    if (inputhist::g_cache && c.valid && c.key == L.key) {
        const int room = g_cap - g_n, k = c.n < room ? c.n : (room > 0 ? room : 0);
        std::memcpy(&g_inst[g_n], c.q, (size_t)k * sizeof(Inst));
        g_n += k;
        g_ihHits.fetch_add(1, std::memory_order_relaxed);
        return c.ts;
    }
    const int before = g_n;
    const float ts = inputhist_draw::Emit(L, skin);
    c.n = g_n - before;
    std::memcpy(c.q, &g_inst[before], (size_t)c.n * sizeof(Inst));
    c.ts = ts;
    c.key = L.key;
    c.valid = g_n < g_cap;  // a capped (truncated) build is not cached: the next frame may have more room
    g_ihMisses.fetch_add(1, std::memory_order_relaxed);
    return ts;
}

void BuildOverlay(UINT W, UINT H, int64_t now) {
    g_n = 0;
    g_cap = kMaxInst - kMenuReserve;
    if (g_fadeActive) {
        const float fa = FadeAlphaAt(now);
        if (fa >= 0.5f) AddQuad(0, 0, (float)W, (float)H, kSolid, (uint32_t)std::min(255.0f, fa + 0.5f) << 24);
        else if (g_fade.to <= 0) InterlockedExchange(&g_fadeActive, 0);
    }
    g_nMain = 0;
    g_menuScale = 0;
    g_nPad = 0;
    g_padScale = 0;
    g_padSkin = -1;
    const float sc = CounterScaleImpl(W, H);
    const float k1080 = (float)H / 1080.0f;
    const float margin = kCornerPx;  // #corners: flush with the screen corner (was 8 * sc)
    const float offX = (float)OffsetX() * k1080, offY = (float)OffsetY() * k1080;
    const bool right = g_cfg.pos == 1 || g_cfg.pos == 3;  // TopRight / BottomRight anchor to the right edge
    const bool bottom = g_cfg.pos >= 2;

    // human #156704: the FPS counter, controller and input display hide while a game menu is open ([Menu] HideOverlaysInGameMenus);
    // notices, the startup popup and the mod menu still draw
    const bool ovHide = menu::OverlaysHiddenForGameMenu();
    Line counter;
    if (g_cfg.fpsCounter && !ovHide) {
        if (!g_st.haveRates) {
            counter.add(kWhite, "FPS: --");
        } else if (!g_st.haveReal) {
            counter.add(kWhite, "FPS: %.0f", g_st.presentFps);  // unknown build: presented frames only
        } else {
            // FPS = frames the game rendered and presented; FG FPS = frames shown incl. generated ones; "game N Hz" =
            // engine update ticks, shown only when they differ from the rendered rate (ticks without a Present)
            char tick[32] = "";
            if (g_st.tickFps > 0 && std::fabs(g_st.tickFps - g_st.realFps) > std::max(2.0, 0.1 * g_st.realFps))
                snprintf(tick, sizeof(tick), " (game %.0f Hz)", g_st.tickFps);
            counter.add(kWhite, "FPS: %.0f", g_st.realFps);
            if (g_st.fgActive) counter.add(kCyan, " FG");
            if (g_st.fgActive) counter.add(kCyan, " | FG FPS: %.0f", g_st.presentFps);
            else counter.add(kGray, " | FG: off%s", tick);
            if (g_st.fgActive && tick[0]) counter.add(kGray, "%s", tick);
            if (g_cfg.frameTime && g_st.frameMs > 0) counter.add(kWhite, " | %.1f ms", g_st.frameMs);
            if (g_cfg.speed && g_st.speed > 0) {
                const bool ok = g_st.speed > 0.97 && g_st.speed < 1.03;
                counter.add(ok ? kGreen : kYellow, " | %.2fx", g_st.speed);
            }
        }
    }

    Line pop[10];
    int np = 0;
    float popAlpha = 0;
    if (g_cfg.popup && g_firstDraw && !menu::IsOpen()) {
        const double t = Secs(now - g_firstDraw) - g_cfg.popupDelay;
        if (t >= 0 && t < g_cfg.popupSeconds) {
            popAlpha = (float)std::min({1.0, t / 0.3, (g_cfg.popupSeconds - t) / 1.5});
            const int total = g_info.applied + g_info.skipped;
            Line& h = pop[np++];
            h.add(g_info.skipped ? kYellow : kGreen, "Nioh3EngineFix v%s loaded - %d/%d fixes active", g_info.version.c_str(),
                  g_info.applied, total);
            if (g_info.skipped && !g_info.skippedNames.empty()) h.add(kYellow, " (skipped: %s)", g_info.skippedNames.c_str());
            if (!g_info.known) pop[np++].add(kYellow, "Unknown game build - engine readouts off");
            const FgStatus fs = FrameGen();
            Line& fg = pop[np++];
            fg.add(kWhite, "Frame generation: ");
            if (fs.setting == 0) {
                fg.add(kGray, "off in game settings");
            } else if (fs.active) {
                fg.add(kCyan, "%s active", FgActiveName());
                fg.add(kWhite, " (%.0f -> %.0f fps)", fs.realFps, fs.presentFps);
            } else if (FgName(fs.setting)) {
                if (fs.measured) fg.add(kYellow, "%s on in settings but NOT running", FgName(fs.setting));
                else fg.add(kWhite, "%s on in settings, measuring...", FgName(fs.setting));
            } else {
                fg.add(kWhite, !g_st.haveRates ? "measuring..." : !g_st.haveReal ? "unknown" : "off");
            }
            if (const char* up = fs.upscaler >= 0 ? FgTypeName(fs.upscaler) : nullptr) fg.add(kGray, " | upscaler %s", up);
            if (const char* why = FgReason(fs)) pop[np++].add(kOrange, "  %s", why);
            const int renIdx = ReadCfg(kRvaRenFps);
            static const int kTiers[3] = {30, 60, 120};
            const int cap = renIdx >= 0 && renIdx <= 2 ? kTiers[renIdx] : 0;
            Line& v = pop[np++];
            if (g_info.vrr) {
                v.add(kWhite, "VRR timing: ");
                v.add(kGreen, "on");
                if (cap) v.add(kWhite, " - %d fps cap (limiter %u)", cap, vrr_capCur);
                if (g_st.haveRates && g_st.speed > 0)
                    v.add(g_st.speed > 0.97 && g_st.speed < 1.03 ? kGreen : kYellow, ", game speed %.2fx", g_st.speed);
            } else {
                v.add(kWhite, "VRR timing: ");
                v.add(kGray, "off");
                if (cap) v.add(kWhite, " - %d fps cap (stock: slow-down below it)", cap);
            }
            if (ReadCfg(kRvaDynamicFps) == 1)
                pop[np++].add(kOrange, "WARNING: 'FPS dynamic adjustment' is ON - set it OFF");
            if (menu::Enabled()) pop[np++].add(kWhite, "Mod menu: %s", menu::OpenHint());
            Line& p = pop[np++];
            if (!g_info.wine.empty())
                p.add(kWhite, "Proton/Wine %s detected - L1 %s, F1 %s", g_info.wine.c_str(), StateStr(g_info.l1), StateStr(g_info.f1));
            else
                p.add(kWhite, "Windows - L1 %s, F1 %s", StateStr(g_info.l1), StateStr(g_info.f1));
        }
    }

    Line note[4];
    int nn = 0;
    float noteAlpha = 0;
    const LONG nst = g_noticeState;
    if (nst == 1 && g_firstDraw && !menu::IsOpen()) {
        const bool popupBusy = g_cfg.popup && Secs(now - g_firstDraw) < (double)g_cfg.popupDelay + g_cfg.popupSeconds;
        if (!popupBusy) {
            g_noticeStart = now;
            InterlockedExchange(&g_noticeState, 2);
        }
    } else if (nst == 2) {
        const double t = Secs(now - g_noticeStart);
        if (menu::IsOpen() || t >= g_noticeSecs) {
            InterlockedExchange(&g_noticeState, 3);
        } else {
            noteAlpha = (float)std::min({1.0, t / 0.3, ((double)g_noticeSecs - t) / 1.5});
            for (int i = 0; i < g_noticeLines && nn < 4; ++i)
                note[nn++].add(i == 0 ? kOrange : i == 1 ? kWhite : kGray, "%s", g_noticeText[i].c_str());
        }
    }

    // stack: counter first, popup next to it (below for top positions, above for bottom positions)
    const float x = right ? (float)W - margin - offX : margin + offX;
    const float gap = 4 * sc, lineH = (osdfont::kH + 2) * sc, pad = 4 * sc;
    float y = bottom ? (float)H - margin - offY : kCornerPx + offY;  // top: flush with the corner
    auto place = [&](const Line* l, int n, float a) {
        if (n <= 0) return;
        const float h = n * lineH + 2 * pad - 4 * sc;
        if (bottom) {
            y -= h;
            DrawBlock(l, n, x, y, right, sc, a);
            y -= gap;
        } else {
            DrawBlock(l, n, x, y, right, sc, a);
            y += h + gap;
        }
    };
    if (counter.n) place(&counter, 1, 1.0f);
    if (np && popAlpha > 0) place(pop, np, popAlpha);
    if (nn && noteAlpha > 0) place(note, nn, noteAlpha);
    g_nMain = g_n;
    // controller display (padviz.h): top-left below the game's HUD bars (DefaultOffsetY) and below the counter when that sits there;
    // its own quad group: textured sprites from the skin's atlas (bound for this group only)
    if (padviz::g_on && !ovHide) {
        const bool tl = g_cfg.pos == 0;
        float px = 16.0f * k1080, py = kCornerPx + (float)DefaultOffsetY(0) * k1080;  // #38199: moved up with the FPS overlay (was 160 px down)
        if (tl) {
            px = margin + offX;
            if (g_cfg.fpsCounter) py = std::max(py, kCornerPx + offY + (osdfont::kH + 2) * sc + 8 * sc);
        }
        const int skin = padviz::Style();
        {   // user position (% of the free space): 0/0 = the default top-left spot
            const float ps = padviz::Scale(H, skin), pw = padviz::SkinFor(skin).canvasW * ps, ph = padviz::SkinFor(skin).canvasH * ps;
            px += std::max(0.0f, (float)W - px - pw) * (float)padviz::g_posX / 100.0f;
            py += std::max(0.0f, (float)H - py - ph) * (float)padviz::g_posY / 100.0f;
        }
        if (PadAtlasReady(skin) && padviz::Draw(px, py, H, (uint64_t)GetTickCount64(), skin)) {
            g_padScale = 1.0f;  // sprites only (no text in this group)
            g_padSkin = skin;
        } else {
            g_n = g_nMain;
        }
    }
    // input history (inputhist_draw.h): same quad group (its face-button glyphs are the controller display's atlas sprites; its
    // numbers are text, so this group then carries the text scale). Left: below the FPS counter and, when the controller picture sits
    // top-left, below that; right: the top-right corner. Stays visible while the mod menu is open (#38920).
    if (inputhist::g_on && !ovHide) {
        const int skin = padviz::Style();
        const uint64_t nowMs = (uint64_t)GetTickCount64();
        if (PadAtlasReady(skin) && padviz::Live(nowMs)) {
            const bool rightSide = inputhist::g_side != 0;
            float ix = rightSide ? (float)W - kCornerPx : margin + offX;
            float iy = kCornerPx + (float)DefaultOffsetY(0) * k1080;
            if (!rightSide) {
                if (g_cfg.fpsCounter && g_cfg.pos == 0) iy = std::max(iy, margin + offY + (osdfont::kH + 2) * sc + 8 * sc);
                if (padviz::g_on && padviz::g_posX <= 0 && padviz::g_posY <= 0)
                    iy += padviz::SkinFor(skin).canvasH * padviz::Scale(H, skin) + 8.0f * k1080;
            }
            const int before = g_n;
            inputhist_draw::Layout L;
            inputhist_draw::Prepare(L, W, H, ix, iy, rightSide, nowMs, skin);
            const float ts = InputHistEmit(L, skin);
            if (ts > 0) {
                g_padScale = ts;
                g_padSkin = skin;
            } else {
                g_n = before;
            }
        }
    }
    g_nPad = g_n;
    g_cap = kMaxInst;  // the menu may use the reserve
    g_menuScale = menu::Draw(W, H);  // mod menu / pause hint / hold indicator (menu.cpp), drawn at its own scale
    if (g_menuScale <= 0) g_n = g_nPad;
}

// ---- D3D12 drawing context (one per swapchain; rebuilt when the presenting swapchain changes) -----------------------
template <class T>
void SafeRelease(T*& p) {
    if (p) p->Release();
    p = nullptr;
}

struct Ctx {
    IDXGISwapChain* sc = nullptr;    // identity only - NO reference held (would block the game's swapchain teardown)
    IDXGISwapChain3* sc3 = nullptr;  // same object, no reference held; only used inside its own Present
    ID3D12CommandQueue* q = nullptr;
    ID3D12Device* dev = nullptr;
    ID3D12Fence* fence = nullptr;
    HANDLE ev = nullptr;
    uint64_t fenceVal = 0, slotVal[kRing] = {};
    ID3D12CommandAllocator* alloc[kRing] = {};
    ID3D12GraphicsCommandList* cl = nullptr;
    ID3D12DescriptorHeap* rtv = nullptr;
    UINT rtvInc = 0;
    ID3D12Resource* upload = nullptr;
    uint8_t* mapped = nullptr;
    ID3D12RootSignature* rs = nullptr;
    ID3D12PipelineState* pso = nullptr;
    // controller-display atlases: SRV heap slot 0 = null SRV (nothing uploaded yet), 1 = Xbox, 2 = DualSense (each written once,
    // before any command list references it)
    ID3D12DescriptorHeap* srv = nullptr;
    UINT srvInc = 0;
    ID3D12Resource* tex[2] = {};
    ID3D12Resource* texUp[2] = {};  // staging buffer, released once the copy's fence value passed
    uint64_t texUpVal[2] = {};
    // external layers: SRV heap slots 3 + i; one default-heap texture (exact image size) + one staging buffer each
    ID3D12Resource* ltex[kLayers] = {};
    ID3D12Resource* lstage[kLayers] = {};
    uint8_t* lmap[kLayers] = {};
    UINT lpitch[kLayers] = {};
    int lw[kLayers] = {}, lh[kLayers] = {};
    uint64_t lgen[kLayers] = {}, lstageVal[kLayers] = {};
    bool lready[kLayers] = {};  // texture holds an image and is in PIXEL_SHADER_RESOURCE
    DXGI_FORMAT psoFmt = DXGI_FORMAT_UNKNOWN;
    uint64_t frame = 0;
    int64_t lastPresent = 0;
    bool qFallback = false;  // q came from ExecuteCommandLists, not from the swapchain
    bool ok = false;
};
Ctx g_ctx;
// #173519 (human #173504 'overlays flickering crazy'): with FSR frame generation the proxy present (#172664) draws into
// the REAL frames only; the generated frames in between are built from the game's own FG inputs, so the overlay showed
// on every other displayed frame. The FG presenter presents every displayed frame on the real swapchain, whose own
// present queue (IDXGISwapChain::GetDevice) is ordered with that Present: a second context there draws the overlay
// onto real and generated frames alike, after FidelityFX's composite and before the flip.
Ctx g_fgCtx;
bool g_fgCtxDead = false;          // the presenter's swapchain gave no DIRECT queue of its own: proxy drawing stays
int g_fgQueueWaits = 0;  // presents waited for a presenter queue since the last good build
// #190920: a rebuild cap over a whole session turned the overlay off for good after 16 normal frame-generation toggles
// or menu visits (the game pauses FG in menus). Only rebuilds that come too fast (two presenters fighting) stop it now.
constexpr int kChurnBuilds = 16;
constexpr double kChurnSecs = 30.0;
struct Churn {
    int64_t at[kChurnBuilds] = {};
    int n = 0;
};
// true = kChurnBuilds rebuilds already happened inside the last kChurnSecs
bool Churning(const Churn& c, int64_t now) {
    return c.n >= kChurnBuilds && Secs(now - c.at[c.n % kChurnBuilds]) < kChurnSecs;
}
void NoteBuild(Churn& c, int64_t now) { c.at[c.n++ % kChurnBuilds] = now; }
Churn g_fgChurn;
volatile LONG64 g_fgDrawAt = 0;    // last QPC the presenter drew the overlay
bool FgDrawLive(int64_t now) {
    const LONG64 at = g_fgDrawAt;
    return at && (double)(now - at) / (double)g_freq.QuadPart < 0.1;
}
IDXGISwapChain* g_bad[8] = {};
int g_badN = 0;
int g_ctxBuilds = 0;
Churn g_ctxChurn;  // main overlay context rebuilds (see Churning)
bool g_needQueue = false;  // last BuildCtx failed only because no game DIRECT queue was captured yet
int g_queueWaits = 0;
bool g_queueWaitLogged = false;  // GH #215: the 'retrying' line once per wait streak, not on every present

// Only submissions made by the game itself (Nioh3.exe) or through Streamline's interposer count: the queues that FSR's
// frame-interpolation library (and other middleware) creates internally are DIRECT too, die with their swapchain, and
// crashed the game ~2 s after FG ON -> OFF under Proton (v9 log) when one of them was picked as the overlay queue.
uintptr_t g_eclExeLo = 0, g_eclExeHi = 0, g_eclSlLo = 0, g_eclSlHi = 0;
bool InGameModule(uintptr_t a) {
    static volatile LONG tries = 0;
    auto range = [](HMODULE m, uintptr_t& lo, uintptr_t& hi) {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(m);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const uint8_t*>(m) + dos->e_lfanew);
        lo = (uintptr_t)m;
        hi = lo + nt->OptionalHeader.SizeOfImage;
    };
    if (!g_eclExeHi) {
        if (HMODULE m = GetModuleHandleW(nullptr)) range(m, g_eclExeLo, g_eclExeHi);
    }
    if (!g_eclSlHi && (InterlockedIncrement(&tries) & 63) == 1) {  // sl.interposer may load late - look now and then
        if (HMODULE m = GetModuleHandleW(L"sl.interposer.dll")) range(m, g_eclSlLo, g_eclSlHi);
    }
    return (a >= g_eclExeLo && a < g_eclExeHi) || (g_eclSlHi && a >= g_eclSlLo && a < g_eclSlHi);
}
// True when the instruction that ends at 'ra' (inside Nioh3.exe) is a call through vtable slot 10 = the game calling
// ID3D12CommandQueue::ExecuteCommandLists itself: call [reg+50h] (FF 50..57 50, rsp form FF 54 24 50, an optional REX
// prefix before FF changes nothing here) or the disp32 form FF 90..97 50 00 00 00. Nioh3.exe+4F9114 is FF 50 50.
bool IsEclCallSite(uintptr_t ra) {
    if (ra - 6 < g_eclExeLo || ra > g_eclExeHi) return false;
    const auto* b = reinterpret_cast<const uint8_t*>(ra);
    if (b[-3] == 0xFF && (b[-2] & 0xF8) == 0x50 && b[-2] != 0x54 && b[-1] == 0x50) return true;
    if (b[-4] == 0xFF && b[-3] == 0x54 && b[-2] == 0x24 && b[-1] == 0x50) return true;
    if (b[-6] == 0xFF && (b[-5] & 0xF8) == 0x90 && b[-5] != 0x94 && b[-4] == 0x50 && b[-3] == 0 && b[-2] == 0 && b[-1] == 0)
        return true;
    return false;
}
// GH #215: a capture tool's hook can sit in front of ours. Medal's recorder (gh215u, Main PC) re-hooks
// ExecuteCommandLists after every swapchain recreate, so after the first frame-generation switch every game submit
// arrived from medal-hook64-v2.dll+11D72 (11045 calls, 0 counted as game): no game DIRECT queue was ever captured
// again and the overlay waited forever. When the return address is outside the game, look up to two frames further
// up the stack (the hook's thunk; frames in between must be that same module) for the game's own ExecuteCommandLists
// call site. Only a frame in Nioh3.exe that is that exact call (IsEclCallSite) or a Streamline interposer frame counts,
// so middleware queues (FSR frame interpolation, called from some other game frame) still never count.
bool CallerIsGame(const void* ra) {
    const uintptr_t a = (uintptr_t)ra;
    if (InGameModule(a)) return true;
    void* fr[8];
    const USHORT got = RtlCaptureStackBackTrace(0, 8, fr, nullptr);
    for (USHORT i = 0; i < got; ++i) {
        if ((uintptr_t)fr[i] != a) continue;
        for (USHORT j = i + 1; j < got && j <= i + 2; ++j) {
            const uintptr_t up = (uintptr_t)fr[j];
            if (g_eclSlHi && up >= g_eclSlLo && up < g_eclSlHi) return true;
            if (up >= g_eclExeLo && up < g_eclExeHi) return IsEclCallSite(up);
            // a frame between the hook and the game must be the hook's own module, so a submit from middleware the
            // game called (FSR's own queues) never counts
            HMODULE hook = nullptr, m = nullptr;
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCWSTR)ra, &hook);
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCWSTR)fr[j], &m);
            if (!hook || m != hook) return false;
        }
        return false;
    }
    return false;  // the hook frame was not found (no unwind data): not counted, as before
}

void STDMETHODCALLTYPE HkExecuteCommandLists(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* lists);
// GH #215 ECL caller census (diagnostic, log only). After the swapchain-epoch fix the game never again made a counted
// DIRECT submit after the first frame-generation start (gh215t 03:49:55 -> 03:59, FG on and off): g_gameSubmits stood
// still and the overlay waited forever, while the game kept presenting. This names who really calls ExecuteCommandLists
// for ~3 s after the hook install and after every presenting-swapchain change: return-address module, how many calls,
// how many CallerIsGame counted, queue type, thread; plus whether vtable slot 10 still holds our hook.
struct EclDiagRow {
    HMODULE mod;
    const void* ra;
    LONG calls, game, direct;
    ID3D12CommandQueue* lastQ;
    int lastType;
    DWORD tid;
};
constexpr int kEclDiagRows = 12;
EclDiagRow g_eclDiag[kEclDiagRows] = {};
int g_eclDiagN = 0;
LONG g_eclDiagOther = 0;  // calls that did not fit the table
SRWLOCK g_eclDiagLock = SRWLOCK_INIT;
volatile LONG g_eclDiagOn = 0;
int64_t g_eclDiagUntil = 0;
const char* g_eclDiagWhy = "";
int g_eclDiagDumps = 0;
void** g_eclSlot = nullptr;  // queue vtable slot 10 we patched

void EclDiagNote(const void* ra, ID3D12CommandQueue* q, bool game) {
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)ra, &m);
    AcquireSRWLockExclusive(&g_eclDiagLock);
    EclDiagRow* r = nullptr;
    for (int i = 0; i < g_eclDiagN; ++i)
        if (g_eclDiag[i].mod == m && (m || g_eclDiag[i].ra == ra)) r = &g_eclDiag[i];
    if (!r && g_eclDiagN < kEclDiagRows) {
        r = &g_eclDiag[g_eclDiagN++];
        *r = EclDiagRow{m, ra, 0, 0, 0, nullptr, -1, 0};
    }
    if (r) {
        ++r->calls;
        if (game) ++r->game;
        if (q != r->lastQ) {  // GetDesc only when this row's queue changes (the queue is alive: it is being called)
            r->lastQ = q;
            r->lastType = (int)q->GetDesc().Type;
        }
        if (r->lastType == D3D12_COMMAND_LIST_TYPE_DIRECT) ++r->direct;
        r->ra = ra;
        r->tid = GetCurrentThreadId();
    } else {
        ++g_eclDiagOther;
    }
    ReleaseSRWLockExclusive(&g_eclDiagLock);
}
void EclDiagStart(const char* why) {
    if (g_eclDiagDumps >= 12) return;  // a session with many switches logs the first 12 windows only
    AcquireSRWLockExclusive(&g_eclDiagLock);
    g_eclDiagN = 0;
    g_eclDiagOther = 0;
    g_eclDiagWhy = why;
    g_eclDiagUntil = Qpc() + 3 * g_freq.QuadPart;
    ReleaseSRWLockExclusive(&g_eclDiagLock);
    InterlockedExchange(&g_eclDiagOn, 1);
}
void EclDiagMaybeDump(int64_t now) {
    if (!g_eclDiagOn || now < g_eclDiagUntil) return;
    InterlockedExchange(&g_eclDiagOn, 0);
    ++g_eclDiagDumps;
    AcquireSRWLockExclusive(&g_eclDiagLock);
    const void* slotNow = g_eclSlot ? *(void* volatile*)g_eclSlot : nullptr;
    OLOG("ECL census (3 s %s, GH #215): %d caller module(s), %ld more calls untracked; queue vtable slot 10 = %s; game "
         "submits so far %ld; capture epoch %ld, last counted DIRECT queue %p (epoch %ld)", g_eclDiagWhy, g_eclDiagN,
         (long)g_eclDiagOther, slotNow == (const void*)&HkExecuteCommandLists ? "our hook" : ModuleOf(slotNow).c_str(),
         (long)g_gameSubmits, (long)QEpoch(), (void*)g_lastDirectQ, (long)g_lastDirectEpoch);
    for (int i = 0; i < g_eclDiagN; ++i) {
        const EclDiagRow& r = g_eclDiag[i];
        OLOG("  ECL caller %s: %ld calls (%ld counted as game, %ld on DIRECT), last queue %p type %d, thread %lu",
             ModuleOf(r.ra).c_str(), (long)r.calls, (long)r.game, (long)r.direct, (void*)r.lastQ, r.lastType,
             (unsigned long)r.tid);
    }
    ReleaseSRWLockExclusive(&g_eclDiagLock);
}

void STDMETHODCALLTYPE HkExecuteCommandLists(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* lists) {
    static thread_local bool lastIsDirect = false;
    // #168393 FGS ([Profiler] FgStamp = 0): GPU timestamps around this submission (our two lists join the caller's)
    fgstamp::Call fgsCall;
    struct FgsDone {
        fgstamp::Call& c;
        bool on;
        ~FgsDone() { if (on) fgstamp::After(c); }
    } fgsDone{fgsCall, fgstamp::g_on != 0 && fgstamp::Before(q, n, lists, _ReturnAddress(), fgsCall)};
    const bool fromGame = CallerIsGame(_ReturnAddress());  // once per call (GH #215: may walk the stack)
    tilestats::OnEcl(q, n, fromGame);  // before g_origEcl for EVERY caller (TileBatch correctness)
    struct GqDone {   // GQ_Submit (#149048): after the original call on every return path (no-op unless OnEcl armed this thread)
        bool on;
        ~GqDone() { if (on) gp::OnEclDone(); }
    } gqDone{gp::g_gqHeads != 0};
    if (gp::g_gqHeads || gp::g_fcEcl) gp::OnEcl(q, n, (void* const*)lists, _ReturnAddress(), fromGame);  // 1.7.40 GQ
    if (g_eclDiagOn) EclDiagNote(_ReturnAddress(), q, fromGame);  // GH #215 census (3 s windows)
    if (!fromGame) {
        // 1.7.60-cbu2 CBF: the game's own submissions arrive here too when another hook sits in front of this one (RPF's
        // ExecuteCommandLists thunk: the return address is in the ASI); copying staged constants early is always safe
        if (cbvstage::OnEcl(q, n, lists, reinterpret_cast<cbvstage::EclFn>(g_origEcl))) return;
        g_origEcl(q, n, lists);
        return;
    }
    g_gameSubmits = g_gameSubmits + 1;
    const LONG qe = QEpoch();
    if (q != t_lastQ || qe != t_lastQEpoch) {  // GetDesc only when this thread switches queues (a few times per frame at most)
        t_lastQ = q;                           // or after a swapchain change (a freed queue's address can come back)
        t_lastQEpoch = qe;
        lastIsDirect = q->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT;
    }
    if (lastIsDirect) {
        t_lastDirectQ = q;
        t_lastDirectEpoch = qe;
        g_lastDirectQ = q;
        if (g_lastDirectEpoch != qe) InterlockedExchange(&g_lastDirectEpoch, qe);  // after the queue (AnyDirectQ order)
    }
    scenemirror::OnEcl(q);  // 1.7.57 SBM: this queue waits for the latest scene-buffer copy (once per copy)
    // 1.7.60-cbu2 CBF: staged constants copied to the VRAM ring first (prologue mode submits the game lists itself)
    if (cbvstage::OnEcl(q, n, lists, reinterpret_cast<cbvstage::EclFn>(g_origEcl))) return;
    // 1.7.52/54 CM: mirror copies first; the inline mode submits a prologue list + the game's lists itself (true)
    if (upmirror::OnEcl(q, n, lists, reinterpret_cast<upmirror::EclFn>(g_origEcl))) return;
    g_origEcl(q, n, lists);
}

// Another thread's game DIRECT queue is safe only when this thread is not the FSR presenter. With FG off the
// game's Present (empty thread name, Nioh3.exe) is not the thread that calls ExecuteCommandLists, so refusing
// that queue left the menu blank after 600 frames. The FSR presenter must wait for its own queue.
bool OtherThreadQueueOk() {
    return g_anyThreadQueue || (!t_isFsr && !t_foreign);  // GH #133/#134: the DLSS-G pacer is a presenter like FSR's
}

// The game's presenting queue when the swapchain won't say. Returns an AddRef'd queue, or nullptr (the caller
// retries for up to 600 frames). The queue must belong to the device that owns the back buffers.
ID3D12CommandQueue* CapturedQueue(IDXGISwapChain* sc) {
    if (!g_origEcl) return nullptr;
    ID3D12CommandQueue* const own = ThreadDirectQ();
    ID3D12CommandQueue* q = own ? own : OtherThreadQueueOk() ? AnyDirectQ() : nullptr;
    if (!q) {
        static volatile LONG loggedEpoch = 0;  // once per swapchain change (the caller retries every frame)
        if (((t_lastDirectQ && !own) || (g_lastDirectQ && !AnyDirectQ())) &&
            InterlockedExchange(&loggedEpoch, QEpoch()) != QEpoch())
            OLOG("queue capture from before the swapchain change not used (this thread %p, any thread %p) - waiting for "
                 "the game's next DIRECT submit (GH #215)", (void*)t_lastDirectQ, (void*)g_lastDirectQ);
        return nullptr;
    }
    q->AddRef();
    ID3D12Device *qDev = nullptr, *bufDev = nullptr;
    ID3D12Resource* buf = nullptr;
    q->GetDevice(IID_PPV_ARGS(&qDev));
    if (SUCCEEDED(sc->GetBuffer(0, IID_PPV_ARGS(&buf))) && buf) buf->GetDevice(IID_PPV_ARGS(&bufDev));
    const bool match = qDev && (!bufDev || bufDev == qDev);
    OLOG("captured DIRECT queue %p (%s, %s thread), device %p (%s); back buffer device %p (%s) -> %s", (void*)q,
         ModuleOf(*(void**)q).c_str(), q == own ? "presenting" : (t_isFsr ? "other-FSR" : "other-game"), (void*)qDev,
         qDev ? ModuleOf(*(void**)qDev).c_str() : "-", (void*)bufDev, bufDev ? ModuleOf(*(void**)bufDev).c_str() : "-",
         match ? (bufDev ? "same device, using it" : "back buffer device unknown, using it") : "DIFFERENT device, not used");
    if (bufDev) bufDev->Release();
    if (buf) buf->Release();
    if (qDev) qDev->Release();
    if (!match) {
        q->Release();
        return nullptr;
    }
    return q;
}

bool IsBad(IDXGISwapChain* sc) {
    for (int i = 0; i < g_badN; ++i)
        if (g_bad[i] == sc) return true;
    return false;
}
void MarkBad(IDXGISwapChain* sc) {
    static int next = 0;
    g_bad[next] = sc;
    next = (next + 1) % 8;
    g_badN = std::min(g_badN + 1, 8);
}

void WaitIdle(Ctx& c, DWORD ms) {
    if (!c.fence || !c.ev || c.fence->GetCompletedValue() >= c.fenceVal) return;
    if (SUCCEEDED(c.fence->SetEventOnCompletion(c.fenceVal, c.ev))) WaitForSingleObject(c.ev, ms);
}

std::atomic<uint64_t> g_coverContextGeneration{1};
void DestroyCtx(Ctx& c) {
    if (&c == &g_ctx) fwarp::Reset();  // FrameWarp: resources belong to this context's device/queue
    g_coverContextGeneration.fetch_add(1);
    WaitIdle(c, 1500);  // the old context's last submission must be done before anything it uses is released
    if (c.upload && c.mapped) c.upload->Unmap(0, nullptr);
    for (int i = 0; i < 2; ++i) {
        SafeRelease(c.tex[i]);
        SafeRelease(c.texUp[i]);
    }
    for (int i = 0; i < kLayers; ++i) {
        if (c.lstage[i] && c.lmap[i]) c.lstage[i]->Unmap(0, nullptr);
        SafeRelease(c.lstage[i]);
        SafeRelease(c.ltex[i]);
    }
    SafeRelease(c.srv);
    SafeRelease(c.pso);
    SafeRelease(c.rs);
    SafeRelease(c.upload);
    SafeRelease(c.rtv);
    SafeRelease(c.cl);
    for (auto& a : c.alloc) SafeRelease(a);
    SafeRelease(c.fence);
    if (c.ev) CloseHandle(c.ev);
    devremoved::Forget(c.dev);
    SafeRelease(c.dev);
    SafeRelease(c.q);
    c = Ctx{};
}

#define CHECK(expr, what)                                                                     \
    do {                                                                                      \
        HRESULT hr_ = (expr);                                                                 \
        if (FAILED(hr_)) {                                                                    \
            OLOG("%s failed (hr %08lX) - overlay off for this swapchain", what, (unsigned long)hr_); \
            return false;                                                             \
        }                                                                                     \
    } while (0)

bool BuildCtx(Ctx& c, IDXGISwapChain* sc) {
    c.sc = sc;
    ++g_ctxBuilds;
    IDXGISwapChain3* sc3 = nullptr;
    CHECK(sc->QueryInterface(IID_PPV_ARGS(&sc3)), "QueryInterface(IDXGISwapChain3)");
    c.sc3 = sc3;
    sc3->Release();  // keep the raw pointer only
    g_needQueue = false;
    HRESULT qhr = sc->GetDevice(IID_PPV_ARGS(&c.q));
    if (FAILED(qhr) || !c.q) {
        c.q = CapturedQueue(sc);
        if (!c.q) {
            g_needQueue = (g_origEcl != nullptr);
            if (!g_needQueue || !g_queueWaitLogged)
                OLOG("IDXGISwapChain::GetDevice(ID3D12CommandQueue) failed (hr %08lX) and %s", (unsigned long)qhr,
                     g_origEcl ? "no usable game queue captured yet - retrying for up to 600 frames"
                               : "ExecuteCommandLists isn't hooked - overlay off for this swapchain");
            if (g_needQueue) g_queueWaitLogged = true;
            return false;
        }
        c.qFallback = true;
        g_queueWaits = 0;
        g_queueWaitLogged = false;
        OLOG("IDXGISwapChain::GetDevice(ID3D12CommandQueue) failed (hr %08lX, swapchain %s) - drawing on the game's "
             "captured DIRECT queue instead", (unsigned long)qhr, ModuleOf(*(void**)sc).c_str());
    }
    dxgidiag::QueueInfo(sc, c.q, c.qFallback);
    const D3D12_COMMAND_QUEUE_DESC qd = c.q->GetDesc();
    if (qd.Type != D3D12_COMMAND_LIST_TYPE_DIRECT) {
        OLOG("swapchain queue is type %d, not DIRECT - overlay off for this swapchain", (int)qd.Type);
        return false;
    }
    CHECK(c.q->GetDevice(IID_PPV_ARGS(&c.dev)), "ID3D12CommandQueue::GetDevice");
    devremoved::NoteDevice(c.dev);  // crash report asks it for GetDeviceRemovedReason (#96825)
    gpuopt::ObserveVrsDevice(c.dev);  // capability probe also runs with VRS off
    DXGI_SWAP_CHAIN_DESC sd{};
    sc->GetDesc(&sd);
    OLOG("swapchain %p: %ux%u fmt %d, %u buffers, swap effect %d, flags %X; queue %p (%s), device %p", (void*)sc,
         sd.BufferDesc.Width, sd.BufferDesc.Height, (int)sd.BufferDesc.Format, sd.BufferCount, (int)sd.SwapEffect,
         sd.Flags, (void*)c.q, ModuleOf(*(void**)c.q).c_str(), (void*)c.dev);

    CHECK(c.dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&c.fence)), "CreateFence");
    c.ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!c.ev) { OLOG("CreateEvent failed"); return false; }
    for (auto& a : c.alloc) CHECK(c.dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a)), "CreateCommandAllocator");
    CHECK(c.dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, c.alloc[0], nullptr, IID_PPV_ARGS(&c.cl)), "CreateCommandList");
    CHECK(c.cl->Close(), "CommandList::Close");

    D3D12_DESCRIPTOR_HEAP_DESC hd{};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    hd.NumDescriptors = kRing;
    CHECK(c.dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&c.rtv)), "CreateDescriptorHeap(RTV)");
    c.rtvInc = c.dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    D3D12_DESCRIPTOR_HEAP_DESC sh{};
    sh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    sh.NumDescriptors = 3 + kLayers;
    sh.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    CHECK(c.dev->CreateDescriptorHeap(&sh, IID_PPV_ARGS(&c.srv)), "CreateDescriptorHeap(SRV)");
    c.srvInc = c.dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    {
        D3D12_SHADER_RESOURCE_VIEW_DESC nd{};
        nd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        nd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        nd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        nd.Texture2D.MipLevels = 1;
        D3D12_CPU_DESCRIPTOR_HANDLE h = c.srv->GetCPUDescriptorHandleForHeapStart();
        for (int i = 0; i < 3 + kLayers; ++i, h.ptr += c.srvInc) c.dev->CreateShaderResourceView(nullptr, &nd, h);
    }

    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = kFontCb + (UINT64)kRing * kSlotBytes;
    rd.Height = 1;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    CHECK(c.dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                         IID_PPV_ARGS(&c.upload)),
          "CreateCommittedResource(upload)");
    D3D12_RANGE none{0, 0};
    void* m = nullptr;
    CHECK(c.upload->Map(0, &none, &m), "Map(upload)");
    c.mapped = (uint8_t*)m;
    memset(c.mapped, 0, kFontCb);
    memcpy(c.mapped, n3_osd_strokes, sizeof(n3_osd_strokes));

    using SerializeFn = HRESULT(WINAPI*)(const D3D12_ROOT_SIGNATURE_DESC*, D3D_ROOT_SIGNATURE_VERSION, ID3DBlob**, ID3DBlob**);
    HMODULE d3d12 = GetModuleHandleW(L"d3d12.dll");
    auto serialize = d3d12 ? reinterpret_cast<SerializeFn>(GetProcAddress(d3d12, "D3D12SerializeRootSignature")) : nullptr;
    if (!serialize) { OLOG("D3D12SerializeRootSignature not found"); return false; }
    D3D12_ROOT_PARAMETER rp[3]{};
    rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    rp[0].Descriptor.ShaderRegister = 0;
    rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    rp[1].Constants.ShaderRegister = 1;
    rp[1].Constants.Num32BitValues = 4;
    rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_DESCRIPTOR_RANGE range{};  // t0: controller-display atlas
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    range.BaseShaderRegister = 0;
    rp[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rp[2].DescriptorTable.NumDescriptorRanges = 1;
    rp[2].DescriptorTable.pDescriptorRanges = &range;
    rp[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC ss{};
    ss.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    ss.AddressU = ss.AddressV = ss.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    ss.MaxLOD = D3D12_FLOAT32_MAX;
    ss.ShaderRegister = 0;
    ss.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC rsd{};
    rsd.NumParameters = 3;
    rsd.pParameters = rp;
    rsd.NumStaticSamplers = 1;
    rsd.pStaticSamplers = &ss;
    rsd.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
    ID3DBlob* blob = nullptr;
    ID3DBlob* err = nullptr;
    HRESULT hr = serialize(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err);
    if (FAILED(hr)) {
        OLOG("D3D12SerializeRootSignature failed (hr %08lX) %s", (unsigned long)hr,
             err ? (const char*)err->GetBufferPointer() : "");
        SafeRelease(err);
        return false;
    }
    SafeRelease(err);
    hr = c.dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&c.rs));
    SafeRelease(blob);
    CHECK(hr, "CreateRootSignature");
    c.ok = true;
    OLOG("drawing context ready (build #%d)", g_ctxBuilds);
    return true;
}

bool EnsurePso(Ctx& c, DXGI_FORMAT fmt) {
    if (c.pso && c.psoFmt == fmt) return true;
    switch (fmt) {
        case DXGI_FORMAT_R8G8B8A8_UNORM:
        case DXGI_FORMAT_B8G8R8A8_UNORM:
        case DXGI_FORMAT_R10G10B10A2_UNORM:
        case DXGI_FORMAT_R16G16B16A16_FLOAT:
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: break;
        default: OLOG("back buffer format %d not supported - overlay off for this swapchain", (int)fmt); return false;
    }
    if (c.pso) {
        WaitIdle(c, 500);  // in-flight lists still reference the old PSO
        SafeRelease(c.pso);
    }
    static const D3D12_INPUT_ELEMENT_DESC il[4] = {
        {"RECT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
        {"GLYPH", 0, DXGI_FORMAT_R32_UINT, 0, 16, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
        {"COLOR", 0, DXGI_FORMAT_R32_UINT, 0, 20, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
        {"UV", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
    };
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
    d.pRootSignature = c.rs;
    d.VS = {kOsdVS, sizeof(kOsdVS)};
    d.PS = {kOsdPS, sizeof(kOsdPS)};
    D3D12_RENDER_TARGET_BLEND_DESC& b = d.BlendState.RenderTarget[0];
    b.BlendEnable = TRUE;
    b.SrcBlend = D3D12_BLEND_SRC_ALPHA;
    b.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    b.BlendOp = D3D12_BLEND_OP_ADD;
    b.SrcBlendAlpha = D3D12_BLEND_ZERO;
    b.DestBlendAlpha = D3D12_BLEND_ONE;
    b.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    b.LogicOp = D3D12_LOGIC_OP_NOOP;
    b.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    d.SampleMask = UINT_MAX;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    d.RasterizerState.DepthClipEnable = TRUE;
    d.DepthStencilState.DepthEnable = FALSE;
    d.DepthStencilState.StencilEnable = FALSE;
    d.InputLayout = {il, 4};
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.NumRenderTargets = 1;
    d.RTVFormats[0] = fmt;
    d.SampleDesc.Count = 1;
    CHECK(c.dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&c.pso)), "CreateGraphicsPipelineState");
    c.psoFmt = fmt;
    OLOG("pipeline created for back buffer format %d", (int)fmt);
    return true;
}

// records the upload of a decoded controller-display atlas into this frame's command list (once per skin and context) and
// writes its SRV. false = could not (the pad group is then dropped for this frame; logged once).
bool EnsurePadTexture(Ctx& c, int skin) {
    if (c.tex[skin]) return true;
    static bool logged = false;
    if (g_padAtlas[skin].state != 2) return false;
    const padviz_png::Atlas& A = g_padAtlas[skin].a;
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC td{};
    td.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    td.Width = (UINT64)A.w;
    td.Height = (UINT)A.h;
    td.DepthOrArraySize = 1;
    td.MipLevels = (UINT16)A.levels;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    ID3D12Resource* tex = nullptr;
    HRESULT hr = c.dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &td, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                IID_PPV_ARGS(&tex));
    if (FAILED(hr) || !tex) {
        if (!logged) OLOG("controller display: CreateCommittedResource(atlas) failed (hr %08lX)", (unsigned long)hr);
        logged = true;
        return false;
    }
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp[12]{};
    UINT rows[12]{};
    UINT64 rowBytes[12]{}, total = 0;
    c.dev->GetCopyableFootprints(&td, 0, (UINT)A.levels, 0, fp, rows, rowBytes, &total);
    D3D12_HEAP_PROPERTIES up{};
    up.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC bd{};
    bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    bd.Width = total;
    bd.Height = 1;
    bd.DepthOrArraySize = 1;
    bd.MipLevels = 1;
    bd.SampleDesc.Count = 1;
    bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ID3D12Resource* stage = nullptr;
    uint8_t* m = nullptr;
    hr = c.dev->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&stage));
    D3D12_RANGE none{0, 0};
    if (FAILED(hr) || !stage || FAILED(stage->Map(0, &none, (void**)&m))) {
        if (!logged) OLOG("controller display: atlas staging buffer failed (hr %08lX)", (unsigned long)hr);
        logged = true;
        SafeRelease(stage);
        tex->Release();
        return false;
    }
    int lw = A.w, lh = A.h;
    for (int l = 0; l < A.levels; ++l) {
        const size_t srcRow = (size_t)lw * 4;
        for (UINT y = 0; y < rows[l] && y < (UINT)lh; ++y)
            memcpy(m + fp[l].Offset + (size_t)y * fp[l].Footprint.RowPitch, &A.px[A.off[l] + y * srcRow], srcRow);
        D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
        dst.pResource = tex;
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.SubresourceIndex = (UINT)l;
        src.pResource = stage;
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint = fp[l];
        c.cl->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        lw = std::max(1, lw / 2);
        lh = std::max(1, lh / 2);
    }
    stage->Unmap(0, nullptr);
    D3D12_RESOURCE_BARRIER br{};
    br.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    br.Transition.pResource = tex;
    br.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    br.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
    br.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    c.cl->ResourceBarrier(1, &br);
    D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sd.Texture2D.MipLevels = (UINT)A.levels;
    D3D12_CPU_DESCRIPTOR_HANDLE h = c.srv->GetCPUDescriptorHandleForHeapStart();
    h.ptr += (SIZE_T)(1 + skin) * c.srvInc;
    c.dev->CreateShaderResourceView(tex, &sd, h);
    c.tex[skin] = tex;
    c.texUp[skin] = stage;
    c.texUpVal[skin] = c.fenceVal + 1;  // the Signal that follows this frame's ExecuteCommandLists
    OLOG("controller display: %s atlas uploaded (%dx%d, %d mips, %llu KB)", skin ? "DualSense" : "Xbox", A.w, A.h, A.levels,
         (unsigned long long)(total >> 10));
    return true;
}

// external layer i: (re)creates its texture when the image size changes and records the copy of a new image into this frame's
// command list. Called after the frame slot's fence wait. false = nothing drawable for it this frame.
bool UpdateLayer(Ctx& c, int i, const ExtLayer& L) {
    static bool logged = false;
    if (c.ltex[i] && (c.lw[i] != L.w || c.lh[i] != L.h)) {
        WaitIdle(c, 500);  // in-flight frames still sample the old texture / read the old staging buffer
        if (c.lmap[i]) c.lstage[i]->Unmap(0, nullptr);
        SafeRelease(c.lstage[i]);
        SafeRelease(c.ltex[i]);
        c.lmap[i] = nullptr;
        c.lready[i] = false;
        c.lgen[i] = 0;
    }
    if (!c.ltex[i]) {
        D3D12_HEAP_PROPERTIES hp{};
        hp.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC td{};
        td.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        td.Width = (UINT64)L.w;
        td.Height = (UINT)L.h;
        td.DepthOrArraySize = 1;
        td.MipLevels = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        HRESULT hr = c.dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &td, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                    IID_PPV_ARGS(&c.ltex[i]));
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
        UINT64 total = 0;
        if (SUCCEEDED(hr)) {
            c.dev->GetCopyableFootprints(&td, 0, 1, 0, &fp, nullptr, nullptr, &total);
            D3D12_HEAP_PROPERTIES up{};
            up.Type = D3D12_HEAP_TYPE_UPLOAD;
            D3D12_RESOURCE_DESC bd{};
            bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
            bd.Width = total;
            bd.Height = 1;
            bd.DepthOrArraySize = 1;
            bd.MipLevels = 1;
            bd.SampleDesc.Count = 1;
            bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            hr = c.dev->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                IID_PPV_ARGS(&c.lstage[i]));
            D3D12_RANGE none{0, 0};
            if (SUCCEEDED(hr)) hr = c.lstage[i]->Map(0, &none, (void**)&c.lmap[i]);
        }
        if (FAILED(hr) || !c.lmap[i]) {
            if (!logged) OLOG("external layer %d: texture %dx%d failed (hr %08lX) - layers off", i, L.w, L.h, (unsigned long)hr);
            logged = true;
            InterlockedExchange(&g_layerFail, 1);
            if (c.lstage[i] && c.lmap[i]) c.lstage[i]->Unmap(0, nullptr);
            c.lmap[i] = nullptr;
            SafeRelease(c.lstage[i]);
            SafeRelease(c.ltex[i]);
            return false;
        }
        c.lpitch[i] = fp.Footprint.RowPitch;
        c.lw[i] = L.w;
        c.lh[i] = L.h;
        c.lstageVal[i] = 0;
        D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
        sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        sd.Texture2D.MipLevels = 1;
        D3D12_CPU_DESCRIPTOR_HANDLE h = c.srv->GetCPUDescriptorHandleForHeapStart();
        h.ptr += (SIZE_T)(3 + i) * c.srvInc;
        c.dev->CreateShaderResourceView(c.ltex[i], &sd, h);
        static int created = 0;
        if (created++ < 8) OLOG("external layer %d: %dx%d texture ready", i, L.w, L.h);
    }
    // a new image: only when the staging buffer's last copy is done (else this frame draws the previous image)
    if (L.gen != c.lgen[i] && c.fence->GetCompletedValue() >= c.lstageVal[i]) {
        const size_t row = (size_t)L.w * 4;
        for (int y = 0; y < L.h; ++y) memcpy(c.lmap[i] + (size_t)y * c.lpitch[i], L.px + (size_t)y * row, row);
        D3D12_RESOURCE_BARRIER br{};
        br.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        br.Transition.pResource = c.ltex[i];
        br.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        if (c.lready[i]) {
            br.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            br.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
            c.cl->ResourceBarrier(1, &br);
        }
        D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
        dst.pResource = c.ltex[i];
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.SubresourceIndex = 0;
        src.pResource = c.lstage[i];
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint.Offset = 0;
        src.PlacedFootprint.Footprint.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        src.PlacedFootprint.Footprint.Width = (UINT)L.w;
        src.PlacedFootprint.Footprint.Height = (UINT)L.h;
        src.PlacedFootprint.Footprint.Depth = 1;
        src.PlacedFootprint.Footprint.RowPitch = c.lpitch[i];
        c.cl->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        br.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        br.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        c.cl->ResourceBarrier(1, &br);
        c.lgen[i] = L.gen;
        c.lstageVal[i] = c.fenceVal + 1;  // the Signal that follows this frame's ExecuteCommandLists
        c.lready[i] = true;
    }
    return c.lready[i];
}

// external layers visible this frame: their quads go after the overlay's (g_n grows); g_layerInst[i] = instance index or -1
void BuildLayers(UINT W, UINT H) {
    for (int i = 0; i < kLayers; ++i) g_layerInst[i] = -1;
    if (g_layerFail) return;
    const uint64_t nowMs = GetTickCount64();
    AcquireSRWLockShared(&g_layerLock);
    for (int i = 0; i < kLayers; ++i) {
        const ExtLayer& L = g_layer[i];
        if (!L.on || !L.px || L.w <= 0 || L.h <= 0 || L.alpha <= 0.0f || nowMs - L.stampMs > (uint64_t)kLayerStaleMs) continue;
        if (g_n >= kMaxInst) break;
        // caller pixels -> back buffer pixels (the same when the back buffer matches the client area); whole pixels keep it sharp
        const float sx = (float)W / (float)L.refW, sy = (float)H / (float)L.refH;
        const float x = std::floor(L.x * sx + 0.5f), y = std::floor(L.y * sy + 0.5f);
        const float w = std::floor(L.w * sx + 0.5f), h = std::floor(L.h * sy + 0.5f);
        const uint32_t a = (uint32_t)std::clamp(L.alpha * 255.0f + 0.5f, 0.0f, 255.0f);
        g_layerInst[i] = g_n;
        g_inst[g_n++] = {x, y, w, h, kSprite, 0x00FFFFFFu | (a << 24), 0, 0, 1, 1};
    }
    ReleaseSRWLockShared(&g_layerLock);
}

// returns true when something was drawn
void NoteProxyQueue(ID3D12CommandQueue* q) {
    if (!q) return;
    AcquireSRWLockExclusive(&g_proxyQLock);
    const bool changed = q != g_proxyQ;
    if (changed) {
        q->AddRef();
        if (g_proxyQ) g_proxyQ->Release();
        g_proxyQ = q;
    }
    ReleaseSRWLockExclusive(&g_proxyQLock);
    if (changed)
        OLOG("FG proxy game queue %p (%s) - the overlay submits on it while the proxy presents (overlay queue %p%s)", (void*)q,
             ModuleOf(*(void**)q).c_str(), (void*)g_ctx.q, (void*)q == (void*)g_ctx.q ? ", same" : ", different");
}

ID3D12CommandQueue* ProxyQueueFor(ID3D12Device* dev) {
    ID3D12CommandQueue* q = nullptr;
    AcquireSRWLockShared(&g_proxyQLock);
    if (g_proxyQ) {
        q = g_proxyQ;
        q->AddRef();
    }
    ReleaseSRWLockShared(&g_proxyQLock);
    if (!q) return nullptr;
    ID3D12Device* qd = nullptr;
    const bool same = SUCCEEDED(q->GetDevice(IID_PPV_ARGS(&qd))) && qd == dev;
    if (qd) qd->Release();
    if (!same) {
        static bool logged = false;
        if (!logged) {
            logged = true;
            OLOG("FG proxy game queue %p is on another device - the overlay keeps its own queue", (void*)q);
        }
        q->Release();
        return nullptr;
    }
    return q;
}

bool DrawFrame(Ctx& c, int64_t now) {
    const UINT idx = c.sc3->GetCurrentBackBufferIndex();
    ID3D12Resource* bb = nullptr;
    if (FAILED(c.sc->GetBuffer(idx, IID_PPV_ARGS(&bb))) || !bb) {
        OLOG("GetBuffer(%u) failed - overlay off for this swapchain", idx);
        c.ok = false;
        return false;
    }
    const D3D12_RESOURCE_DESC bd = bb->GetDesc();
    const UINT W = (UINT)bd.Width, H = bd.Height;
    perfsnap::NoteBackBuffer(W, H);  // #97638 report: output resolution
    bool drawn = false;
    do {
        if (W < 64 || H < 64) break;
        if (!EnsurePso(c, bd.Format)) { c.ok = false; break; }
        BuildOverlay(W, H, now);
        int nOverlay = g_n;  // quads [0, nOverlay) are the overlay's; the external layers' follow
        BuildLayers(W, H);
        if (g_n == 0) break;
        const int slot = (int)(c.frame % kRing);
        if (c.fence->GetCompletedValue() < c.slotVal[slot]) {
            if (FAILED(c.fence->SetEventOnCompletion(c.slotVal[slot], c.ev)) ||
                WaitForSingleObject(c.ev, 50) != WAIT_OBJECT_0) {
                ++g_st.skips;  // GPU far behind: skip the overlay this frame rather than stall the presenter
                break;
            }
        }
        const UINT64 off = kFontCb + (UINT64)slot * kSlotBytes;
        memcpy(c.mapped + off, g_inst, (size_t)g_n * kInstBytes);
        if (FAILED(c.alloc[slot]->Reset()) || FAILED(c.cl->Reset(c.alloc[slot], c.pso))) {
            OLOG("command allocator/list reset failed - overlay off");
            c.ok = false;
            break;
        }
        D3D12_RESOURCE_BARRIER br{};
        br.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        br.Transition.pResource = bb;
        br.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        br.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
        br.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        c.cl->ResourceBarrier(1, &br);
        for (int i = 0; i < 2; ++i)  // staging buffers of finished atlas uploads
            if (c.texUp[i] && c.fence->GetCompletedValue() >= c.texUpVal[i]) SafeRelease(c.texUp[i]);
        for (int i = 0; i < kLayers; ++i) {  // external layers: upload a new image (read under the lock; skipped while the caller writes)
            if (g_layerInst[i] < 0) continue;
            bool ok = false;
            if (TryAcquireSRWLockShared(&g_layerLock)) {
                const ExtLayer& L = g_layer[i];
                if (L.px && L.w > 0 && L.h > 0) ok = UpdateLayer(c, i, L);
                ReleaseSRWLockShared(&g_layerLock);
            } else {
                ok = c.lready[i];
            }
            if (!ok) g_layerInst[i] = -1;
        }
        if (g_padSkin >= 0 && g_nPad > g_nMain && !EnsurePadTexture(c, g_padSkin)) {
            // no atlas on the GPU: drop the pad group (the menu quads after it move down)
            const int drop = g_nPad - g_nMain;
            memmove(c.mapped + off + (size_t)g_nMain * kInstBytes, c.mapped + off + (size_t)g_nPad * kInstBytes,
                    (size_t)(g_n - g_nPad) * kInstBytes);
            g_n -= drop;
            g_nPad = g_nMain;
            g_padSkin = -1;
            nOverlay -= drop;
            for (int i = 0; i < kLayers; ++i)
                if (g_layerInst[i] >= 0) g_layerInst[i] -= drop;
        }
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = c.rtv->GetCPUDescriptorHandleForHeapStart();
        rtv.ptr += (SIZE_T)slot * c.rtvInc;
        c.dev->CreateRenderTargetView(bb, nullptr, rtv);
        c.cl->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
        D3D12_VIEWPORT vp{0, 0, (float)W, (float)H, 0, 1};
        D3D12_RECT sr{0, 0, (LONG)W, (LONG)H};
        c.cl->RSSetViewports(1, &vp);
        c.cl->RSSetScissorRects(1, &sr);
        c.cl->SetGraphicsRootSignature(c.rs);
        const D3D12_GPU_VIRTUAL_ADDRESS va = c.upload->GetGPUVirtualAddress();
        c.cl->SetGraphicsRootConstantBufferView(0, va);
        c.cl->SetDescriptorHeaps(1, &c.srv);
        D3D12_GPU_DESCRIPTOR_HANDLE th = c.srv->GetGPUDescriptorHandleForHeapStart();
        if (g_padSkin >= 0 && c.tex[g_padSkin]) th.ptr += (UINT64)(1 + g_padSkin) * c.srvInc;
        c.cl->SetGraphicsRootDescriptorTable(2, th);
        float bright = 1.0f;
        if (bd.Format == DXGI_FORMAT_R16G16B16A16_FLOAT) bright = 2.5f;  // scRGB: 1.0 = 80 nits
        else if (bd.Format == DXGI_FORMAT_R10G10B10A2_UNORM && g_colorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020)
            bright = 0.55f;  // HDR10 PQ: keep text near 150-200 nits instead of 10000
        // the pixel shader derives font texels from one scale constant, so the counter and the menu are two draws
        float consts[4] = {1.0f / W, 1.0f / H, CounterScaleImpl(W, H), bright * g_cfg.brightness};
        c.cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        D3D12_VERTEX_BUFFER_VIEW vbv{va + off, (UINT)g_n * kInstBytes, kInstBytes};
        c.cl->IASetVertexBuffers(0, 1, &vbv);
        for (int i = 0; i < kLayers; ++i) {  // external layers first: under the fade, the FPS counter and the mod menu
            if (g_layerInst[i] < 0) continue;
            D3D12_GPU_DESCRIPTOR_HANDLE lh = c.srv->GetGPUDescriptorHandleForHeapStart();
            lh.ptr += (UINT64)(3 + i) * c.srvInc;
            c.cl->SetGraphicsRootDescriptorTable(2, lh);
            c.cl->SetGraphicsRoot32BitConstants(1, 4, consts, 0);
            c.cl->DrawInstanced(4, 1, 0, (UINT)g_layerInst[i]);
        }
        c.cl->SetGraphicsRootDescriptorTable(2, th);
        if (g_nMain > 0) {
            c.cl->SetGraphicsRoot32BitConstants(1, 4, consts, 0);
            c.cl->DrawInstanced(4, (UINT)g_nMain, 0, 0);
        }
        if (g_nPad > g_nMain) {
            consts[2] = g_padScale;
            c.cl->SetGraphicsRoot32BitConstants(1, 4, consts, 0);
            c.cl->DrawInstanced(4, (UINT)(g_nPad - g_nMain), 0, (UINT)g_nMain);
        }
        if (nOverlay > g_nPad) {
            consts[2] = g_menuScale;
            c.cl->SetGraphicsRoot32BitConstants(1, 4, consts, 0);
            c.cl->DrawInstanced(4, (UINT)(nOverlay - g_nPad), 0, (UINT)g_nPad);
        }
        std::swap(br.Transition.StateBefore, br.Transition.StateAfter);
        c.cl->ResourceBarrier(1, &br);
        if (FAILED(c.cl->Close())) {
            OLOG("command list Close failed - overlay off");
            c.ok = false;
            break;
        }
        ID3D12CommandList* lists[1] = {c.cl};
        // #172772: inside the FG proxy's Present submit on the proxy's game queue (ordered before the presenter's copy)
        ID3D12CommandQueue* pq = t_inProxyCall ? ProxyQueueFor(c.dev) : nullptr;
        ID3D12CommandQueue* sq = pq ? pq : c.q;
        sq->ExecuteCommandLists(1, lists);
        const HRESULT shr = sq->Signal(c.fence, ++c.fenceVal);
        if (pq) pq->Release();
        if (FAILED(shr)) {
            OLOG("queue Signal failed (device removed?) - overlay off");
            c.ok = false;
            break;
        }
        c.slotVal[slot] = c.fenceVal;
        ++c.frame;
        drawn = true;
    } while (false);
    bb->Release();
    return drawn;
}

// ---- [Latency] MaxFrameLatency: IDXGISwapChain2::SetMaximumFrameLatency on every presenting swapchain that was created
// with DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT (the game's FG chain: flags 0x842). Re-checked every 2 s
// and on a setting change, so swapchain rebuilds (FG toggle, resize) get it again; 0 restores the game's own value.
struct LatEntry {
    IDXGISwapChain* sc = nullptr;
    int64_t checked = 0;
    int want = -1, game = 0, cur = 0, applied = 0, state = 0;
};
LatEntry g_lat[4];
IDXGISwapChain* g_latLast = nullptr;  // the swapchain the menu reports

void ApplyLatency(IDXGISwapChain* sc, int64_t now) {
    LatEntry* e = nullptr;
    for (LatEntry& x : g_lat)
        if (x.sc == sc) e = &x;
    const bool fresh = e == nullptr;
    if (fresh) {
        e = &g_lat[0];
        for (LatEntry& x : g_lat)
            if (x.checked < e->checked) e = &x;  // reuse the least recently checked entry
        *e = LatEntry{};
        e->sc = sc;
    }
    g_latLast = sc;
    const int want = g_cfg.maxLatency;
    if (!fresh && e->want == want && Secs(now - e->checked) < 2.0) return;
    const bool wantChanged = e->want != want;
    e->checked = now;
    e->want = want;
    const bool wasNa = e->state == 2;  // not applicable last time: re-checked quietly (the address may be a new chain)
    IDXGISwapChain2* s2 = nullptr;
    if (FAILED(sc->QueryInterface(IID_PPV_ARGS(&s2))) || !s2) {
        if (want && !wasNa) OLOG("MaxFrameLatency: swapchain %p has no IDXGISwapChain2 - not applicable", (void*)sc);
        e->state = 2;
        return;
    }
    DXGI_SWAP_CHAIN_DESC1 d{};
    if (FAILED(s2->GetDesc1(&d)) || !(d.Flags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT)) {
        if (!wasNa) OLOG("MaxFrameLatency: swapchain %p (flags %X) was not created with FRAME_LATENCY_WAITABLE_OBJECT - not applicable%s",
             (void*)sc, d.Flags, want ? "" : " (setting is 0 anyway)");
        e->state = 2;
        s2->Release();
        return;
    }
    UINT cur = 0;
    if (FAILED(s2->GetMaximumFrameLatency(&cur))) cur = 0;
    if (fresh || wasNa || (int)cur != e->applied) {  // first look, or the game (or a rebuilt chain) changed it: that is its value
        if (!fresh) OLOG("MaxFrameLatency: swapchain %p value is now %u (set by the game)", (void*)sc, cur);
        else OLOG("MaxFrameLatency: swapchain %p (flags %X) - the game's maximum frame latency is %u", (void*)sc, d.Flags, cur);
        e->game = (int)cur;
    }
    const int target = want ? want : e->game;
    if (target > 0 && (int)cur != target) {
        const HRESULT hr = s2->SetMaximumFrameLatency((UINT)target);
        OLOG("MaxFrameLatency: swapchain %p %u -> %d (%s)%s", (void*)sc, cur, target, want ? "setting" : "game's value restored",
             SUCCEEDED(hr) ? "" : " FAILED");
        if (SUCCEEDED(hr)) cur = (UINT)target;
    } else if (wantChanged && !fresh) {
        OLOG("MaxFrameLatency: swapchain %p stays %u", (void*)sc, cur);
    }
    e->applied = (int)cur;
    e->cur = (int)cur;
    e->state = 1;
    s2->Release();
}

// GH #215: the swapchain the overlay follows, kept while its context is not built yet (waiting for a queue) or was
// given up (MarkBad): the next chain still counts as a change, so captures from this one are dropped then.
IDXGISwapChain* g_curSc = nullptr;
int64_t g_curLast = 0;
LONG g_waitSubmits = 0;  // g_gameSubmits at the last counted queue wait

void OnPresent(IDXGISwapChain* sc, cover_present::Ticket* cover) {
    const int64_t now = Qpc();
    EclDiagMaybeDump(now);
    if (sc == g_curSc) g_curLast = now;
    if (sc != g_ctx.sc) {
        if (IsBad(sc)) return;
        if (sc != g_curSc) {
            // another swapchain is presenting: switch only when the current one went quiet (e.g. FG toggled -> new
            // chain). #172664: the FG proxy's game-thread present takes over at once (the bottom chain it feeds never
            // goes quiet).
            // A given-up (MarkBad) chain that keeps presenting does not hold the overlay: the next chain takes over at once.
            if (g_curSc && !IsBad(g_curSc) && Secs(now - g_curLast) < 1.0 && !t_inProxyCall) return;
            if (g_curSc) {
                OLOG("presenting swapchain changed %p -> %p", (void*)g_curSc, (void*)sc);
                InterlockedIncrement(&g_qEpoch);  // GH #215: queue captures from the old chain are not used for the new one
                EclDiagStart("after a presenting-swapchain change");
            }
            g_curSc = sc;
            g_curLast = now;
            g_queueWaits = 0;  // each chain gets its own wait budget
            g_queueWaitLogged = false;
            g_waitSubmits = g_gameSubmits;
        }
        DestroyCtx(g_ctx);
        g_st = Stats{};
        if (Churning(g_ctxChurn, now)) {
            OLOG("swapchain switched %d times in %.0f s - overlay disabled", kChurnBuilds, kChurnSecs);
            InterlockedExchange(&g_disabled, 1);
            return;
        }
        if (!BuildCtx(g_ctx, sc)) {
            DestroyCtx(g_ctx);
            if (g_needQueue) {
                // presenting thread has not submitted yet - try again next frame (not a failure). Only presents with
                // game work since the last one count toward the 600 (GH #215: a loading hitch is not a missing queue).
                const LONG gs = g_gameSubmits;
                const bool counted = gs != g_waitSubmits;
                g_waitSubmits = gs;
                if (!counted || ++g_queueWaits < 600) {
                    --g_ctxBuilds;
                    return;
                }
            }
            NoteBuild(g_ctxChurn, now);
            if (g_needQueue)
                OLOG("no %s DIRECT queue after 600 frames - overlay off for this swapchain%s",
                     t_isFsr ? "FSR-presenter" : t_foreign ? "frame-generation-presenter" : "presenting-thread",
                     (!t_isFsr && !AnyDirectQ()) ? " (ExecuteCommandLists saw no game DIRECT queue on any thread)" : "");
            MarkBad(sc);
            return;
        }
        NoteBuild(g_ctxChurn, now);
    }
    if (!g_ctx.ok) return;
    // the same address can be a NEW swapchain (old one released, e.g. frame generation toggled): its queue tells.
    // A fallback queue is re-checked, except [Debug] OsdAnyThreadQueue = 1 (the old never-re-checked behaviour).
    // The FSR presenter drops a queue that belongs to another thread instead of drawing on it.
    ID3D12CommandQueue* q = g_ctx.q;
    if (!g_ctx.qFallback) {
        q = nullptr;
        if (FAILED(sc->GetDevice(IID_PPV_ARGS(&q))) || !q) return;
        q->Release();
    } else if (!g_anyThreadQueue && (t_isFsr || t_foreign) && !ThreadDirectQ()) {
        // Leave the game thread's context in place. Tearing it down here thrashes the only overlay
        // context, and drawing this present would submit on the game queue from the FSR thread.
        static bool logged = false;
        if (!logged) {
            logged = true;
            OLOG("%s presenter has no own DIRECT queue yet - not drawing on the game queue", t_isFsr ? "FSR" : "frame-generation");
        }
        return;
    } else if (!g_anyThreadQueue && ThreadDirectQ()) {
        q = ThreadDirectQ();
    }
    if (q != g_ctx.q) {
        OLOG("swapchain %p now presents on another queue (%p -> %p) - rebuilding", (void*)sc, (void*)g_ctx.q, (void*)q);
        DestroyCtx(g_ctx);
        g_st = Stats{};
        const bool churn = Churning(g_ctxChurn, now);
        if (churn) OLOG("swapchain queue changed %d times in %.0f s - overlay off for this swapchain", kChurnBuilds, kChurnSecs);
        if (!churn) NoteBuild(g_ctxChurn, now);
        if (churn || !BuildCtx(g_ctx, sc)) {
            DestroyCtx(g_ctx);
            MarkBad(sc);
            return;
        }
    }
    g_ctx.lastPresent = now;
    padlat::OnPresent(g_ctx.q, now);  // 1.7.35 PadLatency: present stamp + GPU-done fence (no-op when off)
    gpuopt::OnFrame();  // once per frame of the drawing (game) swapchain
    gimerge::OnFrame(); // 1.7.29 GIProbe / GIMerge frame counter
    tilestats::OnFrame();
    dsubcount::OnFrame();   // #169579 DSC frame clock (no-op unless [Profiler] DrawSubmitCount = 1)
    samelook::OnPresent();  // 1.7.49 VSMA: calls per frame in the stats line
    livectl::OnFrame();     // 1.7.53 fast testing: the A/B windows' frame clock (no-op unless [Debug] LiveCtl = 1)
    gp::OnFrame();      // GP profiler: reads the timestamps of 6 frames ago
    fgstamp::OnFrame(); // #168566 FGS FgStamp = 3: per-frame call ordinal of the stamped submit site
    if (!g_firstDraw) g_firstDraw = now;  // popup clock starts at the first hooked game frame
    UpdateStats(now);
    menu::OnPresent();  // menu input + runtime switches (needs a working drawing context, checked above)
    if (t_inProxyCall) {  // #172664: the proxy present owns this real frame's tick; the bottom presents only count
        t_proxyTicked = 1;
        g_proxyTickAt = now;
    }
    static bool loggedFirst = false;
    // [Latency] FrameWarp: Mode B (FG-on presentCallback install + safe game-queue HUD-less/UI-mask copy ring)
    // on proxy Present BEFORE original proxy Present; Mode A (FG-off late camera warp) before DrawFrame.
    if (fwarp::NeedsProxyTick()) {
        if (t_inProxyCall && g_ctx.dev) {
            ID3D12CommandQueue* pq = ProxyQueueFor(g_ctx.dev);
            fwarp::OnProxyPresent(g_ctx.dev, pq, now);
            if (pq) pq->Release();
        } else if (!t_inProxyCall && !t_isFsr && !t_foreign) {
            fwarp::OnBottomPresent();
            if (fwarp::On() && g_ctx.sc3) fwarp::Apply(g_ctx.dev, g_ctx.q, g_ctx.sc3, now);
        }
    }
    // #173519: while the FG presenter draws the overlay on every displayed frame (real + generated), the proxy present
    // only ticks; drawing here too would put the overlay into the real frames twice (and only there).
    if (!(t_inProxyCall && FgDrawLive(now)) && DrawFrame(g_ctx, now)) {
        cover->id=menu::CoverDrawn((uint64_t)sc,g_coverContextGeneration.load());
        cover->submitted=cover_present::Valid(cover->id);
        if (!loggedFirst) {
            loggedFirst = true;
            OLOG("first overlay frame drawn (%d quads)", g_n);
        }
        ++g_st.draws;
    }
}

// GitHub #97: the fault line named no address, so a GPU removal (0x887A0005 in the game's fatal box 18 ms later) could not be
// told apart from an overlay bug. The filter copies where it faulted; the handler logs module+offset, the access and the
// device's removal reason (short lines: the crash upload keeps 120 chars per log line).
struct OsdFault {
    void* at;
    ULONG_PTR kind, addr;
    DWORD n;
};
OsdFault g_osdFault{};
int OsdFaultFilter(EXCEPTION_POINTERS* ep) {
    g_osdFault.at = ep->ExceptionRecord->ExceptionAddress;
    g_osdFault.n = ep->ExceptionRecord->NumberParameters;
    g_osdFault.kind = g_osdFault.n >= 1 ? ep->ExceptionRecord->ExceptionInformation[0] : 0;
    g_osdFault.addr = g_osdFault.n >= 2 ? ep->ExceptionRecord->ExceptionInformation[1] : 0;
    return EXCEPTION_EXECUTE_HANDLER;
}
void LogOsdFault(DWORD code) {
    if (!g_log) return;
    char mod[MAX_PATH] = "?";
    HMODULE hm = nullptr;
    uintptr_t off = (uintptr_t)g_osdFault.at;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (const char*)g_osdFault.at, &hm) && hm) {
        char full[MAX_PATH];
        if (GetModuleFileNameA(hm, full, MAX_PATH)) {
            const char* b = strrchr(full, '\\');
            snprintf(mod, sizeof mod, "%s", b ? b + 1 : full);
        }
        off -= (uintptr_t)hm;
    }
    g_log("OSD: exception %08lX while drawing - overlay disabled for this session", code);
    g_log("OSD: fault at %s+0x%llx %s 0x%llx", mod, (unsigned long long)off,
          g_osdFault.n < 2 ? "-" : g_osdFault.kind == 0 ? "read" : g_osdFault.kind == 1 ? "write" : "exec",
          (unsigned long long)g_osdFault.addr);
    char dr[256];
    devremoved::Describe(dr, sizeof dr);
    for (char* p = dr; *p; ++p)
        if (*p == '\r' || *p == '\n') *p = ' ';
    g_log("OSD: gpu %.100s", dr);
}

void OnPresentSafe(IDXGISwapChain* sc, cover_present::Ticket* cover) {
    __try {
        OnPresent(sc,cover);
    } __except (OsdFaultFilter(GetExceptionInformation())) {
        const DWORD code = GetExceptionCode();
        dxgidiag::Note(dxgidiag::Present, dxgidiag::Fault, sc, nullptr, S_OK, false, code);
        InterlockedExchange(&g_disabled, 1);
        __try {
            LogOsdFault(code);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
}

// #173519: the overlay on the frame-generation presenter's own swapchain + queue (real and generated frames alike). The tick
// (menu input, PauseDetect, BuildOverlay state) stays on the proxy present; this only draws the current state.
// Streamline's sl.interposer wraps the frame-generation presenter's real swapchain; its proxy GetDevice gives no queue
// (E_NOINTERFACE). QueryInterface with Streamline's StreamlineRetrieveBaseInterface IID returns the native DXGI swapchain,
// whose GetDevice(ID3D12CommandQueue) is the queue the presenter presents on.
const GUID kSlBaseIid = {0xADEC44E2, 0x61F0, 0x45C3, {0xAD, 0x9F, 0x1B, 0x37, 0x37, 0x92, 0x84, 0xFF}};
IDXGISwapChain* g_fgKey = nullptr;  // the swapchain the presenter calls Present on (proxy); g_fgCtx.sc may be the native one
// native swapchain with its own present queue (raw pointer: the proxy keeps it alive), or nullptr
IDXGISwapChain* NativeWithQueue(IDXGISwapChain* sc, HRESULT* qiHr, HRESULT* devHr) {
    IDXGISwapChain* cand[2] = {sc, nullptr};
    IUnknown* base = nullptr;
    *qiHr = sc->QueryInterface(kSlBaseIid, (void**)&base);
    if (SUCCEEDED(*qiHr) && base) {
        IDXGISwapChain* nat = nullptr;
        if (SUCCEEDED(base->QueryInterface(IID_PPV_ARGS(&nat))) && nat) {
            cand[1] = nat;
            nat->Release();
        }
        base->Release();
    }
    for (IDXGISwapChain* c : cand) {
        if (!c) continue;
        ID3D12CommandQueue* q = nullptr;
        *devHr = c->GetDevice(IID_PPV_ARGS(&q));
        if (SUCCEEDED(*devHr) && q) {
            const bool direct = q->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT;
            q->Release();
            if (direct) return c;
        }
    }
    return nullptr;
}
// The presenter thread's present queue when the swapchain cannot name it: the DIRECT queue this thread last submitted
// on, else the DIRECT queue it last made Wait (FSR's presenter waits on its present queue for the interpolated frame
// right before Present, even when it submits no command lists itself). Both are ordered with this thread's Present.
ID3D12CommandQueue* PresenterThreadQueue() {
    if (ID3D12CommandQueue* own = ThreadDirectQ()) return own;
    static thread_local ID3D12CommandQueue* checked = nullptr;
    static thread_local bool checkedDirect = false;
    static thread_local LONG checkedEpoch = 0;  // a freed queue's address can come back as another type after a change
    const LONG qe = QEpoch();
    ID3D12CommandQueue* w = t_lastWaitEpoch == qe ? t_lastWaitQ : nullptr;  // GH #215: none from before a change
    if (!w) return nullptr;
    if (w != checked || checkedEpoch != qe) {
        checked = w;
        checkedEpoch = qe;
        checkedDirect = w->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT;
    }
    return checkedDirect ? w : nullptr;
}
ID3D12CommandQueue* g_fgThreadQ = nullptr;  // the presenter-thread queue g_fgCtx was built on (nullptr: swapchain's own)
void FgPresenterDraw(IDXGISwapChain* sc, int64_t now) {
    if (g_fgCtxDead || !g_ctx.ok) return;
    ID3D12CommandQueue* const thrQ = PresenterThreadQueue();
    if (g_fgCtx.ok && g_fgKey == sc && g_fgThreadQ && thrQ && thrQ != g_fgThreadQ) {
        OLOG("FG presenter overlay: presenter queue %p -> %p - rebuilding", (void*)g_fgThreadQ, (void*)thrQ);
        g_fgCtx.ok = false;
    }
    if (g_fgKey != sc || !g_fgCtx.ok) {
        if (g_fgCtx.sc) {
            DestroyCtx(g_fgCtx);
            if (g_ctx.dev) devremoved::NoteDevice(g_ctx.dev);  // DestroyCtx forgot the shared device
        }
        g_fgKey = sc;
        g_fgDrawAt = 0;
        g_fgThreadQ = nullptr;
        HRESULT qiHr = E_FAIL, devHr = E_FAIL;
        IDXGISwapChain* nat = NativeWithQueue(sc, &qiHr, &devHr);
        IDXGISwapChain* target = nat ? nat : sc;
        if (!nat && !thrQ) {
            // the first presents after a frame-generation (re)start come before any queue call; counted per start
            static LONG fgWaitSubmits = 0;  // same rule as OnPresent: presents without game work do not count
            const LONG gs = g_gameSubmits;
            const bool counted = gs != fgWaitSubmits;
            fgWaitSubmits = gs;
            if (!counted || ++g_fgQueueWaits < 600) {
                g_fgKey = nullptr;
                return;
            }
        }
        if ((!nat && !thrQ) || IsBad(sc) || Churning(g_fgChurn, now)) {
            OLOG("FG presenter overlay: swapchain %p (%s) %s (Streamline base QI %08lX, GetDevice %08lX) - drawing on real "
                 "frames only", (void*)sc, ModuleOf(*(void**)sc).c_str(),
                 (nat || thrQ) ? "rebuilt too often" : "has no DIRECT present queue we can see", (unsigned long)qiHr,
                 (unsigned long)devHr);
            g_fgCtxDead = true;
            return;
        }
        NoteBuild(g_fgChurn, now);
        const bool needQ = g_needQueue;
        const int builds = g_ctxBuilds;
        const int qWaits = g_queueWaits;
        const bool qWaitLogged = g_queueWaitLogged;
        ID3D12CommandQueue* const savedDirect = t_lastDirectQ;
        const LONG savedEpoch = t_lastDirectEpoch;
        if (!nat) {  // BuildCtx's queue capture takes this thread's queue (device-checked there)
            t_lastDirectQ = thrQ;
            t_lastDirectEpoch = QEpoch();  // thrQ is current (PresenterThreadQueue checked the epoch)
        }
        const bool ok = BuildCtx(g_fgCtx, target);
        t_lastDirectQ = savedDirect;
        t_lastDirectEpoch = savedEpoch;
        g_needQueue = needQ;
        g_ctxBuilds = builds;
        g_queueWaits = qWaits;
        g_queueWaitLogged = qWaitLogged;
        if (!ok || (g_fgCtx.qFallback && g_fgCtx.q != thrQ)) {
            OLOG("FG presenter overlay: context on swapchain %p failed - drawing on real frames only", (void*)target);
            DestroyCtx(g_fgCtx);
            if (g_ctx.dev) devremoved::NoteDevice(g_ctx.dev);
            g_fgCtxDead = true;
            return;
        }
        g_fgQueueWaits = 0;  // built: the next frame-generation start gets its own wait budget
        if (g_fgCtx.qFallback) g_fgThreadQ = thrQ;
        OLOG("FG presenter overlay: drawing on swapchain %p (%s), present queue %p from %s (every displayed frame, #173519)",
             (void*)sc, nat ? (nat == sc ? "own" : "Streamline base") : "proxy", (void*)g_fgCtx.q,
             g_fgThreadQ ? (g_fgThreadQ == savedDirect ? "presenter submit" : "presenter Wait") : "swapchain");
    }
    if (DrawFrame(g_fgCtx, now)) {
        g_fgDrawAt = now;
        InterlockedIncrement64(&g_fgDrawnN);
    } else {
        InterlockedIncrement64(&g_fgMissDraw);
    }
}
void FgPresenterDrawSafe(IDXGISwapChain* sc, int64_t now) {
    InterlockedIncrement64(&g_fgPresN);
    const LONG64 before = g_fgDrawnN + g_fgMissDraw;
    __try {
        FgPresenterDraw(sc, now);
        if (g_fgDrawnN + g_fgMissDraw == before) InterlockedIncrement64(&g_fgMissCtx);
    } __except (OsdFaultFilter(GetExceptionInformation())) {
        const DWORD code = GetExceptionCode();
        InterlockedExchange(&g_disabled, 1);
        __try {
            LogOsdFault(code);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
}

// #172664: the proxy present ticks this frame, or ticked recently and this is the FSR / frame-generation presenter thread
bool ProxyOwnsFrame(int64_t now) {
    if (t_inProxy) return t_proxyTicked != 0;
    const LONG64 at = g_proxyTickAt;
    return (t_isFsr || t_foreign) && at && Secs(now - at) < 0.5;
}

void Hooked(IDXGISwapChain* sc, UINT flags, cover_present::Ticket* cover) {
    cover->outermost=t_depth==1;cover->testPresent=(flags & DXGI_PRESENT_TEST)!=0;
    if (t_depth != 1 || (flags & DXGI_PRESENT_TEST) || g_disabled) return;
    const int64_t now = Qpc();
    CountPresent(sc, now);  // every swapchain, every presenting thread (FG presenter included), lock-free
    NotePresentThread(now);
    if (!t_isFsr) hitchlog::OnGamePresent(now);  // [Debug] HitchLog: game-thread frame gap line (lock-free of the overlay)
    // #97638 report perf snapshot: one ring store per frame, a sample every 250 ms. GH #228 / pc #192103: a present nested in the FG
    // proxy's Present was already counted there (HkProxyPresent), so it is skipped here (no double frame).
    if (!t_isFsr && !t_inProxy) perfsnap::OnGamePresent(now);
    if (!TryAcquireSRWLockExclusive(&g_lock)) {
        // #174105: the FG presenter must draw every displayed frame. The lock is held only by the game thread's proxy tick
        // (ProxyHooked: OnPresent with no presenter dependency, well under a millisecond), so the presenter waits for it;
        // returning here ("just present") put a frame without the overlay on screen each time the two overlapped (the
        // light periodic flicker after v5). Other threads still skip.
        if (t_inProxy || !(t_isFsr || t_foreign) || !ProxyOwnsFrame(now)) return;  // another thread is drawing: just present
        AcquireSRWLockExclusive(&g_lock);
        const LONG64 us = (LONG64)((Qpc() - now) * 1000000 / g_freq.QuadPart);
        InterlockedIncrement64(&g_fgLockWaits);
        InterlockedAdd64(&g_fgLockWaitUs, us);
        for (LONG64 m = g_fgLockWaitMaxUs; us > m; m = g_fgLockWaitMaxUs)
            if (InterlockedCompareExchange64(&g_fgLockWaitMaxUs, us, m) == m) break;
    }
    __try {
        ApplyLatency(sc, now);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (t_isFsr || t_foreign) {
        // #172664: while frame generation runs, the game thread's presents stop reaching this hook, so UpdateStats (which
        // probes the proxy for #154769) never runs; probe from the presenter (cheap reads, a vtable patch once).
        static int64_t lastProbe = 0;
        if (!g_proxyVt && Secs(now - lastProbe) >= 0.25) {
            lastProbe = now;
            ProbeProxy();
        }
    }
    if (!ProxyOwnsFrame(now)) OnPresentSafe(sc, cover);
    else if (!t_inProxy && (t_isFsr || t_foreign)) FgPresenterDrawSafe(sc, now);  // #173519 every displayed frame
    ReleaseSRWLockExclusive(&g_lock);
}

// #172664: the overlay frame on the FG proxy's present (game thread, real frames, the game's own DIRECT queue).
void ProxyHooked(IDXGISwapChain* sc, cover_present::Ticket* cover) {
    cover->outermost = true;
    cover->testPresent = false;
    t_proxyTicked = 0;
    if (t_depth != 0 || g_disabled) return;
    if (!TryAcquireSRWLockExclusive(&g_lock)) return;  // another thread is drawing: the nested bottom present may tick
    t_inProxyCall = 1;
    OnPresentSafe(sc, cover);
    t_inProxyCall = 0;
    ReleaseSRWLockExclusive(&g_lock);
}

HRESULT STDMETHODCALLTYPE HkProxyPresent(IDXGISwapChain* sc, UINT sync, UINT flags) {
    if (flags & DXGI_PRESENT_TEST) return g_origProxyPresent(sc, sync, flags);
    InterlockedIncrement64(&g_nProxy);
    if (t_inProxy) return g_origProxyPresent(sc, sync, flags);  // re-entered: the outer call owns this frame
    // GH #228 / pc #192103: while FG runs the game thread hands its real frames to this proxy and presents 0/s to the bottom
    // chain (only the FSR presenter thread does), so perfsnap's frame ring and menu-open freeze went stale for whole sessions.
    // The proxy's outer call on a non-presenter thread is the rendered frame: count it here (Hooked skips the nested one).
    if (!t_isFsr && t_depth == 0) perfsnap::OnGamePresent(Qpc());
    cover_present::Ticket cover{};
    ProxyHooked(sc, &cover);
    t_inProxy = 1;
    t_proxyWaitSeen = 0;
    const HRESULT hr = g_origProxyPresent(sc, sync, flags);
    t_inProxy = 0;
    t_proxyTicked = 0;
    menu::CoverPresented(cover, g_coverContextGeneration.load(), hr);
    return hr;
}

// 1.7.44 pmode (present mode log + [Latency] VrrPresent): outermost call only, never DXGI_PRESENT_TEST. Thread role from
// NotePresentThread (1 = FidelityFX presenter, 0 = other, -1 = not looked at yet).
bool PresentArgs(IDXGISwapChain* sc, UINT& sync, UINT& flags, const void* caller) {
    if (t_depth != 1 || (flags & DXGI_PRESENT_TEST)) return false;
    return pmode::Filter(sc, sync, flags, caller, t_named ? t_isFsr : -1);
}

HRESULT STDMETHODCALLTYPE HkPresent(IDXGISwapChain* sc, UINT sync, UINT flags) {
    ++t_depth;
    if (t_depth >= kPresentLoopDepth) {  // #38 hook loop: skip every hook, present once on DXGI
        if (loopbrk::Decide(t_depth, kPresentLoopDepth) == loopbrk::Step::Skip) {  // #138: DXGI itself loops back
            if (!InterlockedExchange(&g_presentSkipLogged, 1))
                OLOG("Present still looping after the direct DXGI call (DXGI is patched by another overlay) - nested call dropped");
            --t_depth;
            return S_OK;
        }
        if (!InterlockedExchange(&g_presentLoopLogged, 1))
            OLOG("Present re-entered %d deep on one thread (another overlay's hook loops through ours via %s) - calling DXGI directly%s",
                 t_depth, ModuleOf((const void*)g_origPresent).c_str(), g_realPresent ? "" : " (DXGI address unknown: frame skipped)");
        const HRESULT hr = g_realPresent ? g_realPresent(sc, sync, flags) : S_OK;
        --t_depth;
        return hr;
    }
    auto diag = dxgidiag::Begin(sc, dxgidiag::Present, sync, flags, t_depth,
                              reinterpret_cast<const void*>(g_origPresent), _ReturnAddress());
    const bool passthrough = dxgidiag::Passthrough();
    dxgidiag::Mark(diag, dxgidiag::Overlay, sync, flags);
    cover_present::Ticket cover{};
    if (!passthrough) Hooked(sc, flags, &cover);
    UINT s2 = sync, f2 = flags;
    dxgidiag::Mark(diag, dxgidiag::Filter, sync, flags);
    const bool rw = !passthrough && PresentArgs(sc, s2, f2, _ReturnAddress());
    const HRESULT hr = dxgidiag::Forward(sync, flags, s2, f2, rw,
        [&](UINT si, UINT pf) { return g_origPresent(sc, si, pf); },
        [&](dxgidiag::Stage stage, UINT si, UINT pf, int32_t result) {
            if (stage == dxgidiag::Returned) dxgidiag::Result(diag, result, sc);
            else dxgidiag::Mark(diag, stage, si, pf);
        },
        [&](int32_t result) { pmode::Refused(sc, result); });
    menu::CoverPresented(cover, g_coverContextGeneration.load(), hr);
    dxgidiag::End(diag);
    --t_depth;
    return hr;
}

HRESULT STDMETHODCALLTYPE HkPresent1(IDXGISwapChain1* sc, UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS* p) {
    ++t_depth;
    if (t_depth >= kPresentLoopDepth) {  // #38 hook loop, see HkPresent
        if (loopbrk::Decide(t_depth, kPresentLoopDepth) == loopbrk::Step::Skip) {  // #138, see HkPresent
            if (!InterlockedExchange(&g_presentSkipLogged, 1))
                OLOG("Present1 still looping after the direct DXGI call (DXGI is patched by another overlay) - nested call dropped");
            --t_depth;
            return S_OK;
        }
        if (!InterlockedExchange(&g_presentLoopLogged, 1))
            OLOG("Present1 re-entered %d deep on one thread (another overlay's hook loops through ours via %s) - calling DXGI directly%s",
                 t_depth, ModuleOf((const void*)g_origPresent1).c_str(), g_realPresent1 ? "" : " (DXGI address unknown: frame skipped)");
        const HRESULT hr = g_realPresent1 ? g_realPresent1(sc, sync, flags, p) : S_OK;
        --t_depth;
        return hr;
    }
    auto diag = dxgidiag::Begin(sc, dxgidiag::Present1, sync, flags, t_depth,
                              reinterpret_cast<const void*>(g_origPresent1), _ReturnAddress(), p);
    const bool passthrough = dxgidiag::Passthrough();
    dxgidiag::Mark(diag, dxgidiag::Overlay, sync, flags);
    cover_present::Ticket cover{};
    if (!passthrough) Hooked(sc, flags, &cover);
    UINT s2 = sync, f2 = flags;
    dxgidiag::Mark(diag, dxgidiag::Filter, sync, flags);
    const bool rw = !passthrough && PresentArgs(sc, s2, f2, _ReturnAddress());
    const HRESULT hr = dxgidiag::Forward(sync, flags, s2, f2, rw,
        [&](UINT si, UINT pf) { return g_origPresent1(sc, si, pf, p); },
        [&](dxgidiag::Stage stage, UINT si, UINT pf, int32_t result) {
            if (stage == dxgidiag::Returned) dxgidiag::Result(diag, result, sc);
            else dxgidiag::Mark(diag, stage, si, pf);
        },
        [&](int32_t result) { pmode::Refused(sc, result); });
    menu::CoverPresented(cover, g_coverContextGeneration.load(), hr);
    dxgidiag::End(diag);
    --t_depth;
    return hr;
}

HRESULT STDMETHODCALLTYPE HkSetColorSpace1(IDXGISwapChain3* sc, DXGI_COLOR_SPACE_TYPE cs) {
    // GitHub #100: another overlay (a version.dll proxy) re-hooked SetColorSpace1 around ours and called back through the
    // vtable, so the two hooks recursed until the stack overflowed 6 s after start. Same breaker as Present (#38).
    // GitHub #138: with the Steam overlay that DXGI function is detoured back into the loop, so the depth now also counts
    // the direct call and anything nested below it is dropped (loop_breaker.h).
    struct DepthGuard { DepthGuard() { ++t_csDepth; } ~DepthGuard() { --t_csDepth; } } depthGuard;
    const loopbrk::Step step = loopbrk::Decide(t_csDepth, kPresentLoopDepth);
    if (step == loopbrk::Step::Skip) {
        if (!InterlockedExchange(&g_csSkipLogged, 1))
            OLOG("SetColorSpace1 still looping after the direct DXGI call (DXGI is patched by another overlay via %s) - nested call dropped",
                 ModuleOf((const void*)g_realSetCs1).c_str());
        return S_OK;
    }
    if (step == loopbrk::Step::Direct) {
        if (!InterlockedExchange(&g_csLoopLogged, 1))
            OLOG("SetColorSpace1 re-entered %d deep on one thread (another overlay's hook loops through ours via %s) - calling DXGI directly%s",
                 t_csDepth, ModuleOf((const void*)g_origSetCs1).c_str(), g_realSetCs1 ? "" : " (DXGI address unknown: call skipped)");
        return g_realSetCs1 ? g_realSetCs1(sc, cs) : S_OK;
    }
    dxgidiag::Note(dxgidiag::ColorSpace, dxgidiag::Enter, sc, reinterpret_cast<void*>(g_origSetCs1), S_OK, false, cs);
    HRESULT hr = g_origSetCs1(sc, cs);
    dxgidiag::Note(dxgidiag::ColorSpace, dxgidiag::Returned, sc, reinterpret_cast<void*>(g_origSetCs1), hr, true, cs);
    if (SUCCEEDED(hr)) {
        if (g_colorSpace != (LONG)cs) OLOG("swapchain %p color space -> %d", (void*)sc, (int)cs);
        InterlockedExchange(&g_colorSpace, (LONG)cs);
    }
    return hr;
}

// ---- hook installation ---------------------------------------------------------------------------------------------
bool PatchSlot(void** slot, void* hook, void** orig, const char* name) {
    dxgidiag::Note(dxgidiag::Hook, dxgidiag::Setup, slot, *slot);
    if (*slot == hook) return true;
    DWORD old;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) {
        OLOG("VirtualProtect(vtable %s) failed (%lu)", name, GetLastError());
        return false;
    }
    *orig = *slot;  // published before the slot so the hook never sees a null original
    MemoryBarrier();
    InterlockedExchangePointer(slot, hook);
    DWORD t;
    VirtualProtect(slot, sizeof(void*), old, &t);
    OLOG("hooked %s: vtable slot %p, original %s", name, (void*)slot, ModuleOf(*orig).c_str());
    return true;
}

LRESULT CALLBACK DummyWndProc(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcW(h, m, w, l); }

bool InstallHooks() {
    dxgidiag::Note(dxgidiag::Install, dxgidiag::Enter);
    wchar_t sys[MAX_PATH] = {};
    UINT n = GetSystemDirectoryW(sys, MAX_PATH);
    if (!n || n > MAX_PATH - 16) { OLOG("GetSystemDirectory failed"); return false; }
    const std::wstring d3d12Path = std::wstring(sys) + L"\\d3d12.dll", dxgiPath = std::wstring(sys) + L"\\dxgi.dll";
    // full paths: the bottom-most (system) DXGI, even if a wrapper dxgi.dll (OptiScaler, ReShade...) sits next to the exe
    HMODULE d3d12 = LoadLibraryW(d3d12Path.c_str());
    HMODULE dxgi = LoadLibraryW(dxgiPath.c_str());
    if (!d3d12 || !dxgi) { OLOG("loading system d3d12.dll/dxgi.dll failed (%lu)", GetLastError()); return false; }
    OLOG("system d3d12 %s, dxgi %s", ModuleOf(d3d12).c_str(), ModuleOf(dxgi).c_str());
    auto createDevice = reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(GetProcAddress(d3d12, "D3D12CreateDevice"));
    using CreateFactoryFn = HRESULT(WINAPI*)(REFIID, void**);
    auto createFactory = reinterpret_cast<CreateFactoryFn>(GetProcAddress(dxgi, "CreateDXGIFactory1"));
    if (!createDevice || !createFactory) { OLOG("D3D12CreateDevice/CreateDXGIFactory1 not exported"); return false; }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DummyWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"Nioh3EngineFixOsdDummy";
    RegisterClassExW(&wc);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd) { OLOG("dummy window creation failed (%lu)", GetLastError()); return false; }

    bool ok = false;
    IDXGIFactory2* factory = nullptr;
    ID3D12Device* dev = nullptr;
    ID3D12CommandQueue* q = nullptr;
    IDXGISwapChain1* sc = nullptr;
    do {
        dxgidiag::Note(dxgidiag::Factory, dxgidiag::Enter);
        HRESULT hr = createFactory(IID_PPV_ARGS(&factory));
        dxgidiag::Note(dxgidiag::Factory, dxgidiag::Returned, nullptr, nullptr, hr, true);
        if (FAILED(hr)) { OLOG("CreateDXGIFactory1 failed (hr %08lX)", (unsigned long)hr); break; }
        // D3D12 devices are per-adapter singletons: this returns the game's device (or vkd3d-proton's cached one)
        dxgidiag::Note(dxgidiag::Device, dxgidiag::Enter);
        hr = createDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev));
        dxgidiag::Note(dxgidiag::Device, dxgidiag::Returned, nullptr, nullptr, hr, true);
        if (FAILED(hr)) { OLOG("D3D12CreateDevice failed (hr %08lX)", (unsigned long)hr); break; }
        D3D12_COMMAND_QUEUE_DESC qd{};
        qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        dxgidiag::Note(dxgidiag::CommandQueue, dxgidiag::Enter);
        hr = dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&q));
        dxgidiag::Note(dxgidiag::CommandQueue, dxgidiag::Returned, nullptr, nullptr, hr, true);
        if (FAILED(hr)) { OLOG("CreateCommandQueue failed (hr %08lX)", (unsigned long)hr); break; }
        DXGI_SWAP_CHAIN_DESC1 sd{};
        sd.Width = 64;
        sd.Height = 64;
        sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.SampleDesc.Count = 1;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount = 2;
        sd.Scaling = DXGI_SCALING_STRETCH;
        sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        dxgidiag::Note(dxgidiag::SwapChain, dxgidiag::Enter);
        hr = factory->CreateSwapChainForHwnd(q, hwnd, &sd, nullptr, nullptr, &sc);
        dxgidiag::Note(dxgidiag::SwapChain, dxgidiag::Returned, nullptr, nullptr, hr, true);
        if (FAILED(hr)) { OLOG("dummy CreateSwapChainForHwnd failed (hr %08lX)", (unsigned long)hr); break; }
        void** vt = *reinterpret_cast<void***>(sc);
        void** qvt = *reinterpret_cast<void***>(q);
        OLOG("dummy swapchain %p, vtable %s; dummy queue vtable %s", (void*)sc, ModuleOf(vt).c_str(), ModuleOf(qvt).c_str());
        // In diagnostics mode validate the interface before reading its extended vtable.
        // The off path retains the original installation behavior.
        void** csVt = vt;
        if (dxgidiag::Enabled()) {
            IDXGISwapChain3* sc3 = nullptr;
            const HRESULT qi = sc->QueryInterface(IID_PPV_ARGS(&sc3));
            dxgidiag::Note(dxgidiag::ColorSpace, dxgidiag::Setup, sc, nullptr, qi, true);
            csVt = SUCCEEDED(qi) && sc3 ? *reinterpret_cast<void***>(sc3) : nullptr;
            if (sc3) sc3->Release();
        }
        // release the dummy objects before patching, so none of their calls go through our hooks
        sc->Release();
        sc = nullptr;
        // queue first: by the time Present is hooked the game's queue is being captured (fallback for proxy swapchains)
        if (!PatchSlot(&qvt[kSlotExecuteCommandLists], (void*)&HkExecuteCommandLists, (void**)&g_origEcl, "ExecuteCommandLists"))
            g_origEcl = nullptr;
        else {
            g_eclSlot = &qvt[kSlotExecuteCommandLists];
            EclDiagStart("after the hook install");
        }
        // #172772: names the FG proxy's game queue (first Wait inside the proxy's Present)
        if (!PatchSlot(&qvt[kSlotQueueWait], (void*)&HkQueueWait, (void**)&g_origQueueWait, "CommandQueue::Wait"))
            g_origQueueWait = nullptr;
        if (tilestats::WantsHooks()) tilestats::InstallOnQueueVtable(qvt, /*eclViaOsd=*/g_origEcl != nullptr);
        g_realPresent = reinterpret_cast<PresentFn>(vtdisk::OriginalSlotValue(&vt[kSlotPresent]));
        g_realPresent1 = reinterpret_cast<Present1Fn>(vtdisk::OriginalSlotValue(&vt[kSlotPresent1]));
        OLOG("DXGI Present from disk: %s (slot %s), Present1: %s (slot %s)",
             g_realPresent ? ((void*)g_realPresent == vt[kSlotPresent] ? "same" : "differs") : "unknown", ModuleOf(vt[kSlotPresent]).c_str(),
             g_realPresent1 ? ((void*)g_realPresent1 == vt[kSlotPresent1] ? "same" : "differs") : "unknown", ModuleOf(vt[kSlotPresent1]).c_str());
        bool a = PatchSlot(&vt[kSlotPresent], (void*)&HkPresent, (void**)&g_origPresent, "Present");
        bool b = PatchSlot(&vt[kSlotPresent1], (void*)&HkPresent1, (void**)&g_origPresent1, "Present1");
        if (csVt) g_realSetCs1 = reinterpret_cast<SetCs1Fn>(vtdisk::OriginalSlotValue(&csVt[kSlotSetColorSpace1]));
        if (csVt && !PatchSlot(&csVt[kSlotSetColorSpace1], (void*)&HkSetColorSpace1, (void**)&g_origSetCs1, "SetColorSpace1"))
            OLOG("SetColorSpace1 not hooked - HDR10 text brightness is not adjusted");
        ok = a || b;
    } while (false);
    SafeRelease(sc);
    SafeRelease(q);
    SafeRelease(dev);
    SafeRelease(factory);
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    dxgidiag::Note(dxgidiag::Install, dxgidiag::Returned, nullptr, nullptr, ok ? S_OK : E_FAIL, true);
    return ok;
}

bool InstallGpuOptSafe() {
    __try {
        return gpuopt::InstallNow();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        OLOG("gpuopt: exception %08lX in InstallNow - gpuopt off for this session", GetExceptionCode());
        return false;
    }
}

DWORD WINAPI InstallThread(LPVOID) {
    const DWORD t0 = GetTickCount();
    if (g_info.known) {
        // wait until the engine renders: G exists and its frame counter advances (device + swapchain exist by then)
        uint32_t first = 0;
        bool haveFirst = false, running = false;
        while (GetTickCount() - t0 < 300000) {
            uint8_t* G = EngineG();
            uint32_t fc = 0;
            if (G && Rd(G + kOffFrameCounter, fc)) {
                if (!haveFirst) first = fc, haveFirst = true;
                else if (fc - first >= 30) { running = true; break; }
            }
            Sleep(100);
        }
        if (running) OLOG("engine is rendering (%lu ms after start) - installing the Present hook", GetTickCount() - t0);
        else OLOG("engine frame counter did not advance within %lu ms - installing the Present hook anyway", GetTickCount() - t0);
    } else {
        while (GetTickCount() - t0 < 120000 && !(GetModuleHandleW(L"d3d12.dll") && GetModuleHandleW(L"dxgi.dll"))) Sleep(250);
        Sleep(10000);
        OLOG("unknown build: installing the Present hook %lu ms after start (no engine readouts)", GetTickCount() - t0);
        PSkip_UnknownBuild("EngineFix", "overlay engine readouts (frame / CPU-thread numbers)", nullptr);  // #169438
    }
    if (!InstallHooks()) {
        OLOG("Present hook NOT installed - no overlay this session (the patches are unaffected)");
        menu::Disable("the overlay's Present hook could not be installed");
    } else if (menu::Enabled()) {
        menu::InstallInputHooks();
    }
    // GPU barrier batching (gpuopt.cpp): install its command-list hooks now that the engine renders (it installs by
    // itself later otherwise). A failure only disables gpuopt; the overlay and the patches go on.
    if (gpuopt::GetState() != gpuopt::State::Off && !InstallGpuOptSafe())
        OLOG("gpuopt: hooks not installed (see the GPUOPT: lines) - the overlay and the patches are unaffected");
    // PSO bytecode swap / dump: late path, only does something when the IAT hook missed the engine's device
    if (psoswap::GetState() != psoswap::State::Off) psoswap::InstallNow();
    return 0;
}

float IniFloat(const wchar_t* ini, const wchar_t* sec, const wchar_t* key, float def) {
    wchar_t b[64] = {};
    GetPrivateProfileStringW(sec, key, L"", b, 64, ini);
    if (!b[0]) return def;
    wchar_t* e = nullptr;
    double v = wcstod(b, &e);
    return e == b ? def : (float)v;
}

}  // namespace

OverlaySettings& Overlay() { return g_cfg; }

void SetRateSink(void (*fn)(double rendered, double ticks)) { g_rateSink = fn; }

unsigned long GamePresentTid() { return g_gamePresentTid; }

int64_t GameFrames() {
    const int64_t g = g_nGame;
    if (g) return g;
    int64_t n = 0;
    for (const ScCount& e : g_sc)
        if (e.sc) n += e.n;
    return n;
}

int64_t LastPresentQpc() {
    int64_t last = 0;
    for (const ScCount& e : g_sc) {
        const int64_t t = e.last;
        if (e.sc && t > last) last = t;
    }
    return last;
}

void ShowNotice(const char* const* lines, int n, float seconds) {
    if (g_noticeState != 0 || !lines || n <= 0) return;
    n = std::min(n, 4);
    for (int i = 0; i < n; ++i) g_noticeText[i] = lines[i] ? lines[i] : "";
    g_noticeLines = n;
    g_noticeSecs = std::clamp(seconds, 3.0f, 120.0f);
    InterlockedCompareExchange(&g_noticeState, 1, 0);
}

bool NoticeDone() { return g_noticeState == 3; }
LatencyStatus Latency() {
    LatencyStatus s;
    s.want = g_cfg.maxLatency;
    // prefer the drawing chain (the game's own), else the swapchain that presented last
    const LatEntry* e = nullptr;
    for (const LatEntry& x : g_lat)
        if (x.sc && x.sc == g_ctx.sc && x.state) e = &x;
    if (!e)
        for (const LatEntry& x : g_lat)
            if (x.sc && x.sc == g_latLast) e = &x;
    if (!e) return s;
    // a waitable chain anywhere counts as applicable (with FG the presenter's inner chain may not be waitable)
    for (const LatEntry& x : g_lat)
        if (x.sc && x.state == 1 && e->state != 1) e = &x;
    s.game = e->game;
    s.cur = e->cur;
    s.state = e->state;
    return s;
}
int DefaultOffsetY(int pos) { (void)pos; return 0; }  // #38193: the FPS overlay's top edge matches the mod menu panel (12 px), no 160 px drop
int OffsetX() { return g_cfg.offUser ? g_cfg.offX : 0; }
int OffsetY() { return g_cfg.offUser ? g_cfg.offY : DefaultOffsetY(g_cfg.pos); }

const char* PositionName(int pos) {
    static const char* const k[4] = {"TopLeft", "TopRight", "BottomLeft", "BottomRight"};
    return k[pos & 3];
}
float CounterScale(unsigned H) { return CounterScaleImpl(H * 16 / 9, H); }
void DrawRect(float x, float y, float w, float h, uint32_t abgr) { AddQuad(x, y, w, h, kSolid, abgr); }
bool DrawCoverRect(float w,float h) { const int before=g_n;AddQuad(0,0,w,h,kSolid,0xFF000000);return g_n==before+1; }
float DrawText(float x, float y, const char* text, uint32_t abgr, float scale) { return AddText(x, y, text, abgr, scale); }
void DrawSprite(float x, float y, float w, float h, float u0, float v0, float u1, float v1, uint32_t abgr) {
    AddQuad(x, y, w, h, kSprite, abgr, u0, v0, u1, v1);
}

const char* FgTypeName(int v) {
    switch (v) {
        case 0: return "OFF";
        case 1: return "DLSS";
        case 2: return "FSR";
        case 3: return "XeSS";
        default: return nullptr;
    }
}

FgStatus FrameGen() {
    FgStatus s;
    const int64_t now = Qpc();
    if (g_info.known) {
        s.setting = ReadCfg(kRvaFrameGen);
        s.upscaler = ReadCfg(kRvaUpscaler);
        if (!FgTypeName(s.setting)) s.setting = -1;
        if (!FgTypeName(s.upscaler)) s.upscaler = -1;
    }
    s.measured = g_st.haveRates && g_st.haveReal;
    s.active = g_st.fgActive;
    s.presenter = g_fsrTid && g_lastFsrPresent && Secs(now - g_lastFsrPresent) < 2.0;
    s.realFps = g_st.realFps;
    s.presentFps = g_st.presentFps;
    s.gameThreadFps = g_st.gameThreadFps;
    s.presenterFps = g_st.presenterFps;
    s.pauseReason = menu::GamePauseReason();
    s.tickFps = g_st.tickFps;
    if (g_fgSwitchAt) s.sinceSwitch = Secs(now - g_fgSwitchAt);
    if (s.setting < 0) s.state = kFgUnknown;
    else if (s.setting == 0) s.state = kFgOff;
    else if (s.active) s.state = kFgRunning;
    else if (!s.measured || s.sinceSwitch < 12.0) s.state = kFgStarting;
    else if (s.pauseReason || s.presenter) s.state = kFgPaused;  // presenter alive, no extra frames: menu / loading / cutscene
    else s.state = kFgNotRunning;
    return s;
}

int FgStateText(const FgStatus& s, char* buf, size_t n) {
    switch (s.state) {
        case kFgOff: snprintf(buf, n, "OFF"); return 0;
        case kFgRunning: snprintf(buf, n, "ON - running (%.0f -> %.0f fps)", s.realFps, s.presentFps); return 1;
        case kFgPaused:
            snprintf(buf, n, "ON - paused (%s)", s.pauseReason == 1 ? "game menu open" : s.pauseReason == 2 ? "game paused"
                                                : s.pauseReason == 3 ? "loading" : "menu/loading/cutscene");
            return 2;
        case kFgNotRunning: snprintf(buf, n, "ON - NOT running (no presenter thread)"); return 3;
        case kFgStarting: snprintf(buf, n, "ON - %s", s.measured ? "switching..." : "measuring..."); return 3;
        default: snprintf(buf, n, "unknown build"); return 0;
    }
}

// The setting is only the request: the engine builds the FG swapchain on its display reset (notes\frame-generation.md).
const char* FgReason(const FgStatus& s) {
    if (s.setting <= 0) return nullptr;
    if (s.sinceSwitch < 12.0 && !s.active) return "switching - the game is rebuilding its swapchain (a few seconds)";
    if (!s.measured || s.active) return nullptr;
    if (s.presenter) return "FSR presenter runs but adds no frames (menu, cutscene or loading screen?)";
    switch (s.setting) {
        case 2:
            return g_info.wine.empty() ? "no FSR presenter thread: the FG swapchain was not created - see the log"
                                       : "no FSR presenter thread: FG swapchain not created (Proton/vkd3d?) - see the log";
        case 1: return "DLSS FG selected but no generated frames reach the screen - try FSR";
        default: return "XeSS FG selected but no generated frames reach the screen - try FSR";
    }
}

void NoteFgSwitch() { g_fgSwitchAt = Qpc(); }

void Start(const StartupInfo& si) {
    g_log = si.log;
    dxgidiag::Start(si);
    QueryPerformanceFrequency(&g_freq);
    g_info.version = si.version ? si.version : "";
    g_info.wine = si.wine ? si.wine : "";
    g_info.skippedNames = si.skippedNames ? si.skippedNames : "";
    while (!g_info.skippedNames.empty() && g_info.skippedNames.back() == ' ') g_info.skippedNames.pop_back();
    g_info.base = si.base;
    g_info.known = si.knownBuild;
    g_info.vrr = si.vrr;
    g_info.applied = si.applied;
    g_info.skipped = si.skipped;
    g_info.l1 = si.l1;
    g_info.f1 = si.f1;
    if (si.iniPath) {
        const wchar_t* f = si.iniPath;
        auto I = [&](const wchar_t* sec, const wchar_t* key, int def) { return (int)patchdef::SecIniInt(sec, key, def, f); };
        g_cfg.fpsCounter = I(L"Overlay", L"FpsCounter", g_cfg.fpsCounter);
        g_cfg.frameTime = I(L"Overlay", L"FrameTime", g_cfg.frameTime);
        g_cfg.speed = I(L"Overlay", L"SpeedFactor", g_cfg.speed);
        g_cfg.popup = I(L"General", L"StartupPopup", g_cfg.popup);
        g_cfg.scale = std::clamp(IniFloat(f, L"Overlay", L"Scale", g_cfg.scale), 0.5f, 6.0f);
        g_cfg.brightness = std::clamp(IniFloat(f, L"Overlay", L"Brightness", g_cfg.brightness), 0.1f, 4.0f);
        g_cfg.popupSeconds = std::clamp(IniFloat(f, L"General", L"StartupPopupSeconds", g_cfg.popupSeconds), 2.0f, 60.0f);
        g_cfg.popupDelay = std::clamp(IniFloat(f, L"General", L"StartupPopupDelay", g_cfg.popupDelay), 0.0f, 60.0f);
        wchar_t pos[32] = {};
        GetPrivateProfileStringW(L"Overlay", L"Position", L"TopLeft", pos, 32, f);
        g_cfg.pos = !_wcsicmp(pos, L"TopRight") ? 1 : !_wcsicmp(pos, L"BottomLeft") ? 2 : !_wcsicmp(pos, L"BottomRight") ? 3 : 0;
        g_anyThreadQueue = I(L"Debug", L"OsdAnyThreadQueue", 0) != 0;
        if (g_anyThreadQueue)
            OLOG("[Debug] OsdAnyThreadQueue=1: TEST ONLY - the overlay may draw on another thread's queue (old fallback, "
                 "known to remove the device under FSR FG)");
        {  // -1 = auto by OS: 1 under Wine/Proton (lowest latency, explicit under vkd3d), 0 on native Windows (the game's 1 is already lowest)
            int ml = I(L"Latency", L"MaxFrameLatency", 0);
            g_cfg.maxLatencyAuto = ml < 0;
            if (ml < 0) {
                HMODULE nt = GetModuleHandleW(L"ntdll.dll");
                const bool wn = nt && GetProcAddress(nt, "wine_get_version");
                ml = wn ? 1 : 0;
                OLOG("auto MaxFrameLatency = %d (%s)", ml, wn ? "Proton/Wine" : "native Windows");
            }
            g_cfg.maxLatency = std::clamp(ml, 0, 16);
        }
        {  // [Latency] FrameWarp (fwarp.h): default 0 = off (zero hooks / zero writes / stock behavior)
            fwarp::Cfg fc;
            fc.mode = I(L"Latency", L"FrameWarp", 0);
            fc.fgOn = I(L"Latency", L"FrameWarpFgOn", 1);
            fc.fgOff = I(L"Latency", L"FrameWarpFgOff", 0);
            fc.lag = I(L"Latency", L"FrameWarpLag", 1);
            fc.maxDeg = IniFloat(f, L"Latency", L"FrameWarpMaxDeg", 12.f);
            fc.flip = I(L"Latency", L"FrameWarpFlip", 0);
            fc.logFrames = I(L"Latency", L"FrameWarpLog", 300);
            fc.uiSplit = I(L"Latency", L"FrameWarpUiSplit", 1);
            fc.predict = I(L"Latency", L"FrameWarpPredict", 1);
            fc.capturePrepare = I(L"Latency", L"FrameWarpCapturePrepare", 0);
            fwarp::Init(g_log, fc, si.base ? (uintptr_t)si.base : (uintptr_t)GetModuleHandleW(nullptr));
        }
        const int ox = I(L"Overlay", L"OffsetX", -99999), oy = I(L"Overlay", L"OffsetY", -99999);
        if (ox != -99999 || oy != -99999) {  // pixels at 1080p; a missing key keeps the corner default
            g_cfg.offUser = true;
            g_cfg.offX = std::clamp(ox == -99999 ? 0 : ox, -1900, 1900);
            g_cfg.offY = std::clamp(oy == -99999 ? DefaultOffsetY(g_cfg.pos) : oy, -1060, 1060);
        }
    }
    if (g_cfg.maxLatency) OLOG("MaxFrameLatency=%d (applied to waitable swapchains as they present)", g_cfg.maxLatency);
    OLOG("FpsCounter=%d FrameTime=%d SpeedFactor=%d StartupPopup=%d Position=%d Scale=%.2f Offset=%d,%d (px at 1080p)", g_cfg.fpsCounter,
         g_cfg.frameTime, g_cfg.speed, g_cfg.popup, g_cfg.pos, g_cfg.scale, OffsetX(), OffsetY());
    if (!g_cfg.fpsCounter && !g_cfg.popup && !menu::Enabled() && !padlat::WantsPresentHook() && !pmode::WantsPresentHook() &&
        !upmirror::WantsPresentHook() && !scenemirror::Wanted() && !cbvstage::WantsEclHook() && !dxgidiag::Enabled() &&
        !hitchlog::Enabled() && !fwarp::On()) {
        OLOG("overlay off in ini ([Overlay] FpsCounter=0, [General] StartupPopup=0, [Menu] Enabled=0, [Debug] PresentModeLog=0, "
             "[Latency] VrrPresent=0) - no Present hook");
        return;
    }
    if (HANDLE h = CreateThread(nullptr, 0, InstallThread, nullptr, 0, nullptr)) CloseHandle(h);
    else OLOG("CreateThread failed (%lu)", GetLastError());
}

// #189943 InputHistCache counters (frames the input history panel was replayed / rebuilt)
void InputHistCacheStats(uint64_t* hits, uint64_t* misses) {
    *hits = g_ihHits.load(std::memory_order_relaxed);
    *misses = g_ihMisses.load(std::memory_order_relaxed);
}
}  // namespace osd

// C API for Nioh3Training (GetProcAddress on Nioh3EngineFix.asi). Works only while the overlay hook is installed (FpsCounter / popup / menu on).
//   Nioh3EngineFix_Fade(1, ms)  ramp to black over ms; (0, ms) ramp back to clear. Continues from the current alpha. Returns 1.
//   Nioh3EngineFix_FadeAlpha()  current alpha 0..255 (what the last frame drew), -1 when the overlay is not drawing yet.
extern "C" __declspec(dllexport) int Nioh3EngineFix_Fade(int on, int ms) {
    using namespace osd;
    const int64_t now = Qpc();
    const float cur = FadeAlphaAt(now);
    AcquireSRWLockExclusive(&g_fadeLock);
    g_fade.from = cur;
    g_fade.to = on ? 255.0f : 0.0f;
    g_fade.t0 = now;
    g_fade.ms = ms < 1 ? 1.0f : (float)ms;
    ReleaseSRWLockExclusive(&g_fadeLock);
    InterlockedExchange(&g_fadeActive, 1);
    return 1;
}
extern "C" __declspec(dllexport) int Nioh3EngineFix_FadeAlpha(void) {
    using namespace osd;
    if (!g_ctx.ok || !g_ctx.sc) return -1;
    return (int)(FadeAlphaAt(Qpc()) + 0.5f);
}

// External image layers (Nioh3Training's style meter = 0, boss fight result card = 1, Beyond Infinity trainer = 2, 3 free), drawn into the game's frames.
//   Nioh3EngineFix_LayerSet(id, x, y, w, h, refW, refH, px, stride, alpha)
//     x, y: top-left in the game window's client pixels, refW x refH that client size (scaled to the back buffer); w x h image size.
//     px: premultiplied BGRA rows `stride` bytes apart (copied before returning), or null to keep the last image and only move it,
//     change alpha (0..1) or keep it alive: a layer that is not set again for 1 s is hidden. Returns 1 when accepted.
//   Nioh3EngineFix_LayerHide(id)  stops drawing it.
//   Nioh3EngineFix_LayerLive()    1 while the overlay draws into the game's frames (a frame presented in the last 0.5 s and the layer
//                                 textures work); 0 = use your own window instead.
extern "C" __declspec(dllexport) int Nioh3EngineFix_LayerSet(int id, int x, int y, int w, int h, int refW, int refH, const void* px,
                                                             int stride, float alpha) {
    using namespace osd;
    if (id < 0 || id >= kLayers || w <= 0 || h <= 0 || w > kLayerMax || h > kLayerMax || refW <= 0 || refH <= 0) return 0;
    if (px && stride < w * 4) return 0;
    AcquireSRWLockExclusive(&g_layerLock);
    ExtLayer& L = g_layer[id];
    int ok = 1;
    if (px) {
        const int need = w * h * 4;
        if (need > L.cap) {
            uint8_t* n = (uint8_t*)realloc(L.px, (size_t)need);
            if (n) { L.px = n; L.cap = need; }
            else ok = 0;
        }
        if (ok) {
            for (int r = 0; r < h; ++r) memcpy(L.px + (size_t)r * w * 4, (const uint8_t*)px + (size_t)r * stride, (size_t)w * 4);
            L.w = w;
            L.h = h;
            ++L.gen;
        }
    } else if (!L.px || L.w != w || L.h != h) {
        ok = 0;  // no image of that size yet
    }
    if (ok) {
        L.x = x;
        L.y = y;
        L.refW = refW;
        L.refH = refH;
        L.alpha = alpha < 0 ? 0.0f : alpha > 1 ? 1.0f : alpha;
        L.stampMs = GetTickCount64();
        L.on = true;
    }
    ReleaseSRWLockExclusive(&g_layerLock);
    return ok;
}
extern "C" __declspec(dllexport) void Nioh3EngineFix_LayerHide(int id) {
    using namespace osd;
    if (id < 0 || id >= kLayers) return;
    AcquireSRWLockExclusive(&g_layerLock);
    g_layer[id].on = false;
    ReleaseSRWLockExclusive(&g_layerLock);
}
extern "C" __declspec(dllexport) int Nioh3EngineFix_LayerLive(void) {
    using namespace osd;
    if (g_layerFail || g_disabled || !g_ctx.ok || !g_ctx.sc) return 0;
    const int64_t last = g_ctx.lastPresent;
    return last && Secs(Qpc() - last) < 0.5 ? 1 : 0;
}
