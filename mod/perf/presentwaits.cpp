// presentwaits.cpp - see ../shared/ef/presentwaits.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <intrin.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../Nioh3EngineFix/src/patcher.h"
#include "diag_site.h"
#include "presentorder.h"
#include "../shared/ef/presentwaits.h"
#include "../shared/pattern_skip.h"

extern "C" {
extern uint32_t w6_waiting;
extern uint64_t w6_wakeAll, w6_wakes;
extern uint32_t wl_enable;
extern uint64_t wl_prev, wl_prevSc, wl_closed, wl_dropped, wl_closeHandle;
}

namespace presentwaits {

Settings set;
bool (*noGeneratedFrames)() = nullptr;
volatile LONG g_w6Waits = 0, g_w6Sleeps = 0;
volatile LONG64 g_w6Ticks = 0;
volatile long g_gfWaits = 0, g_gfFallbacks = 0;
volatile long long g_gfTicks = 0;

namespace {
using patcher::Item;
void (*Log)(const char* fmt, ...) = nullptr;
bool s_w6Done = false, s_gfDone = false, s_wlDone = false;
// W6 (present wait, experimental) runtime state
using WaitOnAddress_t = BOOL(WINAPI*)(volatile VOID*, PVOID, SIZE_T, DWORD);
WaitOnAddress_t g_waitOnAddress = nullptr;
volatile uint32_t g_w6Enable = 0;
int64_t g_w6SpinTicks = 0;
DWORD g_w6TimeoutMs = 1;
// GF (GPU-fence waits) runtime state
volatile uint32_t g_gfEnable = 0;
DWORD g_gfTls = TLS_OUT_OF_INDEXES;  // per-thread auto-reset event (created lazily, never closed)
DWORD g_gfTimeoutMs = 100;           // per wait round; the engine's loop re-checks the fence after every return

void LoadW6(const ef::LoadCtx& c) {
    set.w6 = c.autoNum(L"Patches", L"W6", set.w6, 1, 1, "present-wait spin -> WaitOnAddress; Wine: power goes to the GPU; Windows PC2 -0.2..-0.5 cores, no hitches (#124475/#124575)");
    set.w6SpinUs = std::clamp(c.num(L"Tuning", L"W6_SpinUs", set.w6SpinUs), 0, 2000);
    set.w6TimeoutMs = std::clamp(c.num(L"Tuning", L"W6_TimeoutMs", set.w6TimeoutMs), 1, 16);
}
void LoadGf(const ef::LoadCtx& c) {
    set.gf = c.autoNum(L"Patches", L"GF", set.gf, 1, 0, "Wine: removes ~0.6 core of fence spin; Windows: +0.38 pct fps, below the keep bar");
    set.gfTimeoutMs = std::clamp(c.num(L"Tuning", L"GF_TimeoutMs", set.gfTimeoutMs), 1, 1000);
}
void LoadWl(const ef::LoadCtx& c) { set.wl = c.num(L"Patches", L"WL", set.wl); }

void InstallW6(const ef::InstallCtx& c) {
    Log = c.log;
    if (set.w6) {  // #anybuild: any build - W6 / W6W sites by pattern + original bytes, deps by their own patterns (DepsOk)
        HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
        if (!kb) kb = LoadLibraryW(L"api-ms-win-core-synch-l1-2-0.dll");
        auto wait = kb ? reinterpret_cast<WaitOnAddress_t>(GetProcAddress(kb, "WaitOnAddress")) : nullptr;
        auto wake = kb ? GetProcAddress(kb, "WakeByAddressAll") : nullptr;
        if (!wait || !wake) Log("W6: WaitOnAddress/WakeByAddressAll not available - skipped");
        s_w6Done = c.group("W6", wait && wake, [&]() {
            if (!c.known) {  // #anybuild: the replaced call (xor ecx,ecx ; call [rip+x]) must still be Sleep(0) on another build
                Item* w = c.item("W6");
                const uint8_t* p = w ? w->addr + 2 : nullptr;  // FF 15 disp32
                void* const* slot = p && p[0] == 0xFF && p[1] == 0x15 ? reinterpret_cast<void* const*>(p + 6 + *(const int32_t*)(p + 2)) : nullptr;
                // #292: by WHICH import slot the call reads (the import directory's KERNEL32.dll!Sleep), not by the pointer the slot
                // holds right now: the ASI loader shims that slot until IATS undoes it (later in this function), so the old
                // "*slot == kernel32!Sleep" test refused W6 on every other build that runs behind Ultimate ASI Loader.
                void* const* sleepSlot = patcher::ImportSlot(c.base, "KERNEL32.dll", "Sleep");
                if (!slot || !c.inModule((uintptr_t)slot) || slot != sleepSlot) {
                    Log("W6: the replaced call is not KERNEL32 Sleep on this game build - skipped");
                    PSkip_Off("EngineFix", "W6", "W6");
                    return false;
                }
            }
            g_waitOnAddress = wait;
            w6_wakeAll = (uint64_t)(uintptr_t)wake;
            g_w6SpinTicks = (int64_t)set.w6SpinUs * c.qpcFreq / 1000000;
            g_w6TimeoutMs = (DWORD)set.w6TimeoutMs;
            g_w6Enable = set.w6User ? 1u : 0u;  // LoadOnlyCpuFixes: off outside loads unless W6 is set in the ini
            return true;
        });
        if (s_w6Done) {
            if (c.group("W6W", true, nullptr))
                Log("W6: hybrid present wait on (spin %d us, then WaitOnAddress, %d ms timeout); waker at the Present "
                    "thread's flag clear installed", set.w6SpinUs, set.w6TimeoutMs);
            else
                Log("W6: waker NOT installed - waits end by the %d ms WaitOnAddress timeout instead", set.w6TimeoutMs);
        }
    }
}
// ---- GF: GPU-fence Sleep(0) spins (7D9E66 main-thread FenceWait, 117D9F worker fence poll) -> event wait
void InstallGf(const ef::InstallCtx& c) {
    s_gfDone = c.on("GF", [&]() {
        g_gfTls = TlsAlloc();
        if (g_gfTls == TLS_OUT_OF_INDEXES) { Log("GF: TlsAlloc failed"); return false; }
        g_gfTimeoutMs = (DWORD)set.gfTimeoutMs;
        g_gfEnable = set.gfUser ? 1u : 0u;  // LoadOnlyCpuFixes: off outside loads unless GF is set in the ini
        return true;
    });
    if (s_gfDone) Log("GF: GPU-fence waits use SetEventOnCompletion + an event wait (%lu ms rounds) instead of Sleep(0)", g_gfTimeoutMs);
}
// ---- WL: close the previous frame's frame-latency waitable handle (4A5338; notes\memory-leaks.md 5.3)
void InstallWl(const ef::InstallCtx& c) {
    s_wlDone = c.on("WL", [&]() {
        HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
        auto ch = k32 ? GetProcAddress(k32, "CloseHandle") : nullptr;
        if (!ch) { Log("WL: CloseHandle not found"); return false; }
        wl_closeHandle = (uint64_t)(uintptr_t)ch;
        wl_enable = 1;
        return true;
    });
}

void TickWl(unsigned sec) {
    if (s_wlDone && sec % 30 == 0) {
        static uint64_t pC = 0;
        const uint64_t cl = wl_closed;
        Log("stats/s WL: waitable handles closed %llu (total %llu, switch %s; 0 = no waitable swapchain, e.g. Proton); "
            "dropped unclosed on a swapchain change %llu",
            (unsigned long long)((cl - pC) / 30), (unsigned long long)cl, wl_enable ? "ON" : "off",
            (unsigned long long)wl_dropped);
        pC = cl;
    }
}
void TickGf(unsigned sec) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    if (s_gfDone && sec % 30 == 0) {
        static long pW = 0, pF = 0;
        static long long pT = 0;
        const long w = g_gfWaits, fb = g_gfFallbacks;
        const long long tk = g_gfTicks;
        Log("stats/s GF: fence waits %ld, avg wait %.0f us, fallbacks to Sleep(0) %ld (switch %s)", (w - pW) / 30,
            w > pW ? (double)(tk - pT) * 1e6 / (double)f.QuadPart / (double)(w - pW) : 0.0, (fb - pF) / 30,
            g_gfEnable ? "ON" : "off");
        pW = w; pF = fb; pT = tk;
    }
}

// ---- DPW (presentorder.h): two call sites in E6A50 (2.02: 7D9B6C), one group
presentorder::Order g_dpw;
bool s_dpwDone = false;

void LoadDPW(const ef::LoadCtx& c) { set.dpw = std::clamp(c.num(L"Patches", L"DPW", set.dpw), 0, 2); }
void InstallDPW(const ef::InstallCtx& c) {
    s_dpwDone = c.on("DPW", [&]() {
        Item* w = c.item("DPW1");
        Item* u = c.item("DPW2");
        if (!w || !w->addr || !u || !u->addr || u->addr - w->addr != 0x12) return false;  // both in the one function
        g_dpw.wait = reinterpret_cast<void (*)(uint8_t*)>(ef::Callee(w->addr));
        g_dpw.update = reinterpret_cast<void (*)(void*, uint8_t*)>(ef::Callee(u->addr));
        if (!c.inModule((uintptr_t)g_dpw.wait) || !c.inModule((uintptr_t)g_dpw.update)) return false;
        uint64_t option = 0;  // FRAME_GENERATION
        if (!c.gameAddr(0x45BB008, option, "DPW", nullptr)) return false;
        g_dpw.fgSetting = reinterpret_cast<const volatile int*>(option);
        g_dpw.enable = set.dpw == 1;
        return true;
    });
    if (s_dpwDone) c.log("DPW: the first token of a frame goes to the command thread before the wait for the last Present: %s (live: Tuning.DPW = 0 / 1)",
                         g_dpw.enable ? "on" : "installed, off");
}
void TickDPW(unsigned sec) {
    if (!s_dpwDone) return;
    InterlockedExchange(&g_dpw.fg, noGeneratedFrames && noGeneratedFrames() ? 0 : 1);
    if (sec % 30 || !g_dpw.enable) return;
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    static LONG pF = 0, pA = 0;
    static LONG64 pT = 0;
    const LONG n = g_dpw.frames, a = g_dpw.ahead;
    const LONG64 t = g_dpw.ticks;
    if (N3EngineFix_Log) N3EngineFix_Log("stats/s DPW: frames %ld, last Present still running %ld, command thread started %.0f us earlier%s", (n - pF) / 30, (a - pA) / 30,
        a > pA ? (double)(t - pT) * 1e6 / (double)f.QuadPart / (a - pA) : 0.0, g_dpw.fg ? " (frame generation: stock order)" : "");
    pF = n; pA = a; pT = t;
}
bool TuneDPW(const char* key, const char* val, char* reply, size_t n) {
    if (_stricmp(key, "DPW") != 0) return false;
    if (strcmp(val, "0") != 0 && strcmp(val, "1") != 0) { snprintf(reply, n, "DPW must be 0 or 1 (got %s)", val); return false; }
    if (!s_dpwDone) { snprintf(reply, n, "DPW is not installed: set [Patches] DPW = 1 or 2 and start the game again"); return false; }
    g_dpw.enable = atoi(val) != 0;
    snprintf(reply, n, "DPW = %s", val);
    N3EngineFix_Log("LIVE tuning: %s", reply);
    return true;
}

struct W6Counts {
    LONG w6w, w6s;
    LONG64 w6t;
    uint64_t w6k;
};
W6Counts g_prev;  // at the last "stats/s exp" line
W6Counts Take() { return {g_w6Waits, g_w6Sleeps, g_w6Ticks, w6_wakes}; }
void StatsW6(char* out, size_t cap) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    const W6Counts n = Take();
    const LONG w6n = n.w6w - g_prev.w6w;
    const double w6us = w6n > 0 ? (double)(n.w6t - g_prev.w6t) * 1e6 / (double)f.QuadPart / w6n : 0.0;
    snprintf(out, cap, "W6 waits %ld avg %.0f us (slept %ld, spun %ld, wakes %llu)", w6n / 30, w6us,
             (n.w6s - g_prev.w6s) / 30, (w6n - (n.w6s - g_prev.w6s)) / 30, (unsigned long long)((n.w6k - g_prev.w6k) / 30));
    g_prev = n;
}

const ef::SwitchRow kW6Row = {"W6", &set.w6User, &s_w6Done, &g_w6Enable};
const ef::SwitchRow kGfRow = {"GF", &set.gfUser, &s_gfDone, &g_gfEnable};
const ef::SwitchRow kWlRow = {"WL", &set.wl, &s_wlDone, reinterpret_cast<volatile uint32_t*>(&wl_enable)};
}  // namespace

void ApplyLoadOnly(bool loadOnly) {
    set.gfUser = set.gf;
    set.w6User = set.w6;
    if (loadOnly) {  // install GF/W6 regardless (their words follow gfUser/w6User outside loads)
        if (!set.gf) set.gf = 1;
        if (!set.w6) set.w6 = 1;
    }
}
volatile uint32_t* GfSwitch() { return s_gfDone ? &g_gfEnable : nullptr; }
volatile uint32_t* W6Switch() { return s_w6Done ? &g_w6Enable : nullptr; }
void StatsBegin() { g_prev = Take(); }

const ef::Feature kW6 = {"W6", &LoadW6, &InstallW6, nullptr, &StatsW6, nullptr, &kW6Row, 1};
const ef::Feature kGF = {"GF", &LoadGf, &InstallGf, &TickGf, nullptr, nullptr, &kGfRow, 1};
const ef::Feature kDPW = {"DPW", &LoadDPW, &InstallDPW, &TickDPW, nullptr, &TuneDPW};
const ef::Feature kWL = {"WL", &LoadWl, &InstallWl, &TickWl, nullptr, nullptr, &kWlRow, 1};

// ---- DPW: main thread, in place of the two calls
extern "C" void caveDpwWait(uint8_t* dev) { g_dpw.Wait(dev); }
extern "C" void caveDpwUpdate(void* pool, uint8_t* dev) { g_dpw.Update(pool, dev); }

// ---- W6: replaces the Sleep(0) of 7D9E90 `while ([ctx+7728h]) Sleep(0)` (the main thread waiting for the Present
// thread to return from Present). Hybrid: pause-spin for W6_SpinUs, then WaitOnAddress on the flag byte with a
// W6_TimeoutMs timeout per round until it clears (the timeout bounds the latency if a wake is ever missed). The waker
// (caveW6Wake at the clear, 1A822D9) calls WakeByAddressAll when w6_waiting > 0. Switched off: one Sleep(0), as stock.
extern "C" void W6Wait(uint8_t* ctx) {
    volatile uint8_t* flag = ctx + 0x7728;
    if (!g_w6Enable) {
        Sleep(0);
        return;
    }
    LARGE_INTEGER t0, now;
    QueryPerformanceCounter(&t0);
    bool slept = false;
    if (g_w6SpinTicks > 0) {
        const int64_t end = t0.QuadPart + g_w6SpinTicks;
        for (unsigned i = 1; *flag; ++i) {
            _mm_pause();
            if ((i & 15) == 0) {
                QueryPerformanceCounter(&now);
                if (now.QuadPart >= end) break;
            }
        }
    }
    for (;;) {
        uint8_t v = *flag;
        if (!v) break;
        InterlockedIncrement(reinterpret_cast<volatile LONG*>(&w6_waiting));  // full barrier before the re-check
        if (*flag) {
            g_waitOnAddress(flag, &v, 1, g_w6TimeoutMs);
            slept = true;
        }
        InterlockedDecrement(reinterpret_cast<volatile LONG*>(&w6_waiting));
    }
    QueryPerformanceCounter(&now);
    InterlockedIncrement(&g_w6Waits);
    if (slept) InterlockedIncrement(&g_w6Sleeps);
    InterlockedAdd64(&g_w6Ticks, now.QuadPart - t0.QuadPart);
    diag::NoteWait(N3PB_W6, t0.QuadPart, now.QuadPart);
}

// ---- GF: replaces the Sleep(0) of `while (fence->GetCompletedValue() < value) Sleep(0)` (7D9E1C event == NULL path,
// 117D6C p2 == NULL path). Registers a per-thread auto-reset event with ID3D12Fence::SetEventOnCompletion (vtbl+48h,
// the call the engine itself makes when it has an event) and waits on it. The caller's loop re-checks the fence after
// every return, so a timeout or a stale signal only costs one more round. If SetEventOnCompletion fails, or no event
// can be made, it falls back to the stock Sleep(0) for that round. Switched off: Sleep(0), as stock.
extern "C" void GfWait(void** pf, uint64_t value) {
    if (!g_gfEnable) {
        Sleep(0);
        return;
    }
    void* fence = pf ? *pf : nullptr;
    HANDLE ev = g_gfTls != TLS_OUT_OF_INDEXES ? (HANDLE)TlsGetValue(g_gfTls) : nullptr;
    if (!ev && g_gfTls != TLS_OUT_OF_INDEXES) {
        ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (ev) TlsSetValue(g_gfTls, ev);
    }
    if (!fence || !ev) {
        InterlockedIncrement(&g_gfFallbacks);
        Sleep(0);
        return;
    }
    using SetEvOnCompl = HRESULT(STDMETHODCALLTYPE*)(void* self, UINT64 value, HANDLE ev);
    auto setEv = reinterpret_cast<SetEvOnCompl>((*reinterpret_cast<void***>(fence))[9]);  // ID3D12Fence vtbl+48h
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    const HRESULT hr = setEv(fence, value, ev);
    if (FAILED(hr)) {
        InterlockedIncrement(&g_gfFallbacks);
        Sleep(0);
        return;
    }
    WaitForSingleObject(ev, g_gfTimeoutMs);
    QueryPerformanceCounter(&t1);
    InterlockedIncrement(&g_gfWaits);
    InterlockedAdd64(&g_gfTicks, t1.QuadPart - t0.QuadPart);
    diag::NoteWait(N3PB_GF, t0.QuadPart, t1.QuadPart);
}

}  // namespace presentwaits
