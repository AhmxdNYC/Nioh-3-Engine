// haptics.cpp - see ../shared/ef/haptics.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <algorithm>
#include <cstdio>

#include "../shared/ef/haptics.h"
#include "../Nioh3EngineFix/src/patcher.h"
#include "../shared/gamerva.h"
#include "../shared/pattern_skip.h"

extern "C" uint64_t hv_loop, hv_exit;
extern "C" uint32_t hv_enable;

namespace haptics {

Settings set;

namespace {

volatile LONG g_hvPaces = 0;  // HV: 1 ms sleeps inserted in the haptic stream loop
HANDLE g_hvTimer = nullptr;  // HV: own high-resolution timer (Sleep(1) is 15.6 ms without a 1 ms timer request)
// HV timing (#165630): the real pause per pass and the loop period (pass start to pass start), so a report proves the
// haptic stream keeps its pace, not only the CPU drop. Sums/max are per 30 s window (Tick swaps them to 0).
volatile LONG64 g_hvPauseUs = 0, g_hvPeriodUs = 0;
volatile LONG g_hvPauseMaxUs = 0, g_hvPeriodMaxUs = 0, g_hvPeriods = 0;
void (*g_padsText)(char* out, int cap) = nullptr;  // InstallCtx::connectedPadsText
int g_hvState = 0;  // HV log (#165609): 0 = HV=0 in the ini, 1 = installed, 2 = HV=1 but NOT installed (stock loop)

void Load(const ef::LoadCtx& c) {
    set.hv = c.num(L"Patches", L"HV", set.hv) ? 1 : 0;
    if (!c.controllerFeatures) set.hv = 0;  // human 2026-12-13: the game reads its pads on stock code
}

// HV (#165354, report #193): the PlayStation-pad haptic stream loop of [App]AdvancedVibrationThread (0x2975210) has no
// wait; HV sleeps 1 ms per pass. Single site on that thread only; the buffers hold far more than 1 ms of audio.
void Install(const ef::InstallCtx& c) {
    g_padsText = c.connectedPadsText;
    if (!set.hv) return;
    const bool hvOn = c.group("HV", true, [&]() {
        patcher::Item* it = c.item("HV");
        if (!it || !it->addr) return false;
        const uint8_t* a = it->addr;  // 84 C0 | 0F 85 rel32 (loop head 297536E) | 41 8B DC (exit 29759F0)
        if (a[0] != 0x84 || a[1] != 0xC0 || a[2] != 0x0F || a[3] != 0x85) return false;
        const uintptr_t head = (uintptr_t)(a + 8) + *reinterpret_cast<const int32_t*>(a + 4);
        if (head != (uintptr_t)(c.base + Grva(0x297536E))) {
            c.log("HV: loop head differs from 297536E - stock retained");
            PSkip_Off("EngineFix", "HV haptics wait", "HV");  // #168694 fail-soft report
            return false;
        }
        if (!g_hvTimer) g_hvTimer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        if (!g_hvTimer) { c.log("HV: no high-resolution timer - stock retained"); return false; }
        hv_loop = (uint64_t)head;
        hv_exit = (uint64_t)(uintptr_t)(a + 8);
        hv_enable = 1;
        return true;
    });
    g_hvState = hvOn ? 1 : 2;
    c.log("HV: %s (haptic stream loop 2975210: 1 ms sleep per pass instead of a spin; #165354)", hvOn ? "installed" : "NOT installed (stock)");
}

// ---- HV log (#165609, human #165607): proof line for report #193 (a PlayStation pad's haptics thread spinning a core).
// Every 30 s on the stats thread: the HV state, the connected pads (name + family), the CPU use of the game's
// [App]AdvancedVibrationThread over the window (GetThreadTimes delta, % of one core), the HV sleeps, and the session mean and
// peak so the last line is the summary. Read-only; works with HV = 0 too (the before arm). Logged when the thread used
// >= 0.5 % or HV slept in the window, at the first tick, and every 5 min otherwise.
using HvGetDescFn = HRESULT(WINAPI*)(HANDLE, PWSTR*);
void Tick(unsigned s) {
    if (s % 30) return;
    const int sec = (int)s;
    static const HvGetDescFn getDesc = [] {
        HMODULE k = GetModuleHandleW(L"kernelbase.dll");
        if (!k) k = GetModuleHandleW(L"kernel32.dll");
        return k ? reinterpret_cast<HvGetDescFn>(GetProcAddress(k, "GetThreadDescription")) : nullptr;
    }();
    static HANDLE th = nullptr;
    static uint64_t pCpu = 0, pWall = 0, sumCpu = 0, sumWall = 0;
    static double peak = 0.0;
    static LONG pH = 0;
    auto ft = [](const FILETIME& f) { return ((uint64_t)f.dwHighDateTime << 32) | f.dwLowDateTime; };
    if (th) {
        DWORD code = 0;
        if (!GetExitCodeThread(th, &code) || code != STILL_ACTIVE) { CloseHandle(th); th = nullptr; }
    }
    if (!th && getDesc) {  // find the thread by its name (the game sets it); rescanned each tick until found
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snap != INVALID_HANDLE_VALUE) {
            THREADENTRY32 te{};
            te.dwSize = sizeof(te);
            const DWORD pid = GetCurrentProcessId();
            for (BOOL ok = Thread32First(snap, &te); ok && !th; ok = Thread32Next(snap, &te)) {
                if (te.th32OwnerProcessID != pid) continue;
                HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, te.th32ThreadID);
                if (!h) continue;
                PWSTR d = nullptr;
                if (SUCCEEDED(getDesc(h, &d)) && d) {
                    if (wcsstr(d, L"AdvancedVibration")) th = h;
                    LocalFree(d);
                }
                if (h != th) CloseHandle(h);
            }
            CloseHandle(snap);
        }
        pCpu = pWall = 0;
    }
    FILETIME c, e, k, u, now;
    GetSystemTimeAsFileTime(&now);
    double pct = -1.0;
    if (th && GetThreadTimes(th, &c, &e, &k, &u)) {
        const uint64_t cpu = ft(k) + ft(u), wall = ft(now);
        if (pWall && wall > pWall) {
            pct = 100.0 * (double)(cpu - pCpu) / (double)(wall - pWall);
            sumCpu += cpu - pCpu;
            sumWall += wall - pWall;
            peak = std::max(peak, pct);
        }
        pCpu = cpu;
        pWall = wall;
    }
    const LONG h = g_hvPaces;
    const LONG sleeps = h - pH;
    pH = h;
    const LONG64 pu = InterlockedExchange64(&g_hvPauseUs, 0), qu = InterlockedExchange64(&g_hvPeriodUs, 0);
    const LONG pm = InterlockedExchange(&g_hvPauseMaxUs, 0), qm = InterlockedExchange(&g_hvPeriodMaxUs, 0);
    const LONG qn = InterlockedExchange(&g_hvPeriods, 0);
    const bool busy = pct >= 0.5 || sleeps > 0;
    if (!busy && sec != 30 && sec % 300 != 0) return;
    char pads[200] = "none";
    if (g_padsText) g_padsText(pads, sizeof(pads));
    static const char* kSt[] = {"off (HV=0)", "ON", "NOT installed (stock loop)"};
    char cur[32] = "thread not started";
    if (th) snprintf(cur, sizeof(cur), pct >= 0 ? "%.1f%%" : "n/a", pct);
    N3EngineFix_Log("stats/s HV: fix %s, pads %s, [App]AdvancedVibrationThread CPU %s of a core (30 s), session mean %.1f%% peak %.1f%%, "
        "loop sleeps %ld/30s | real pause avg %lld us max %ld us | loop period avg %lld us max %ld us (%ld periods)",
        kSt[g_hvState >= 0 && g_hvState <= 2 ? g_hvState : 0], pads, cur,
        sumWall ? 100.0 * (double)sumCpu / (double)sumWall : 0.0, peak, sleeps,
        sleeps > 0 ? (long long)(pu / sleeps) : 0LL, pm, qn > 0 ? (long long)(qu / qn) : 0LL, qm, qn);
}

void HvMax(volatile LONG* m, LONG v) {
    LONG o = *m;
    while (v > o) {
        const LONG r = InterlockedCompareExchange(m, v, o);
        if (r == o) break;
        o = r;
    }
}

}  // namespace

const ef::Feature kHV = {"HV", &Load, &Install, &Tick};

}  // namespace haptics

// ---- HV (#165354): called from caveHapSleep on [App]AdvancedVibrationThread before each further pass of the haptic
// stream loop (XAudio2 GetState + WAV refill). One 1 ms sleep replaces the busy spin; the voice keeps >= 1 buffer queued.
extern "C" void HvPace() {
    using namespace haptics;
    InterlockedIncrement(&g_hvPaces);
    static LONGLONG s_freq = 0, s_last = 0;  // one caller thread ([App]AdvancedVibrationThread)
    if (!s_freq) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); s_freq = f.QuadPart; }
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    if (s_last) {
        const LONGLONG us = (t0.QuadPart - s_last) * 1000000 / s_freq;
        if (us < 1000000) {  // a gap over 1 s = the loop sat idle between effects, not a period
            InterlockedAdd64(&g_hvPeriodUs, us);
            InterlockedIncrement(&g_hvPeriods);
            HvMax(&g_hvPeriodMaxUs, (LONG)us);
        }
    }
    s_last = t0.QuadPart;
    LARGE_INTEGER due;
    due.QuadPart = -10000;  // 1 ms relative, high-resolution: no 15.6 ms default-tick oversleep that could drain the voice
    if (g_hvTimer && SetWaitableTimer(g_hvTimer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(g_hvTimer, 2);
    else Sleep(1);
    QueryPerformanceCounter(&t1);
    const LONGLONG pu = (t1.QuadPart - t0.QuadPart) * 1000000 / s_freq;
    InterlockedAdd64(&g_hvPauseUs, pu);
    HvMax(&g_hvPauseMaxUs, (LONG)(pu > 0x7FFFFFFF ? 0x7FFFFFFF : pu));
}
