// framewaits.cpp - see ../shared/ef/framewaits.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <intrin.h>

#include <algorithm>
#include <cstdio>

#include "../Nioh3EngineFix/src/patch_defaults.h"
#include "../Nioh3EngineFix/src/patcher.h"
#include "diag_site.h"
#include "../shared/ef/framewaits.h"
#include "../shared/ef/row_host.h"
#include "../shared/pattern_skip.h"
#include "drawprep.h"
#include "dswake.h"
#include "fgpace.h"

extern "C" uint64_t l1_callee;

namespace framewaits {

Settings set;
volatile LONG g_l1Enable = 0;
volatile LONG g_w3Count = 0;
volatile LONG g_l1Count = 0;
volatile LONG g_fgCount = 0;
volatile long g_dsWaits = 0;
volatile long long g_dsTicks = 0;

namespace {
using patcher::Item;
void (*Log)(const char* fmt, ...) = nullptr;
bool s_w3Done = false, s_r1Done = false, s_dsDone = false;
efrows::FixState s_l1State = efrows::FixState::Off, s_f1State = efrows::FixState::Off;
ef::NearData* s_near = nullptr;
// W3 / L1 runtime state (the W3/L1/F1/WK/VRR/R1 switches below are also flipped live by the mod menu, menu.cpp)
using PeekMessageA_t = BOOL(WINAPI*)(LPMSG, HWND, UINT, UINT, UINT);
PeekMessageA_t* g_peekSlot = nullptr;  // the game's IAT slot (keeps overlay hooks in the chain)
volatile LONG g_w3Enable = 0;
DWORD g_w3Ms = 1;
// Under Wine/Proton MsgWaitForMultipleObjectsEx(QS_ALLINPUT, MWMO_INPUTAVAILABLE) returns almost immediately (measured
// on a ROG Ally / Bazzite: ~24,000 wakes/s, each with a wineserver round trip), so W3 sleeps there instead.
volatile LONG g_w3UseSleep = 0;
HANDLE g_l1Timer = nullptr;
uint64_t g_l1MarginUs = 1000;
uint64_t g_l1MinUs = 500;
// F1 (FSR frame-generation presenter pacing wait) runtime state
volatile LONG g_fgEnable = 0;
HANDLE g_fgTimer = nullptr;
int64_t g_fgThreshTicks = 0;  // sleep only when more than margin+min remain
int64_t g_fgMarginTicks = 0;  // the last margin is the original QPC spin
int64_t g_qpcFreq = 0;
// #189943 FgSpinTrim (fgpace.h): adaptive F1 spin margin; presenter thread only (fgWait has one caller thread)
bool g_fgTrimOn = false;
fgpace::Trim g_fgTrim;
int64_t g_fgMinTicks = 0;              // L1_MinSleepUs in ticks (threshold = current margin + this)
volatile LONG64 g_fgSpinTicks = 0;     // QPC ticks spun after the timer wake (or whole waits too short to sleep)
volatile LONG64 g_fgPaceWaits = 0;     // fgWait calls with time left
// DS runtime state
volatile uint32_t g_dsEnable = 0;
HANDLE g_dsTimer = nullptr;
uint64_t g_dsTimerSlot = 0;  // #194914: g_base + Grva(kRvaEngineTimer), set by the DS prep only when found
volatile LONG g_dsTid = 0;
int64_t g_dsMarginUs = 150;
bool g_dsAdaptiveWake = false;  // #169820: [Tuning] DS_AdaptiveWake, 0 = old fixed-length sleep (default)
int64_t g_dsDqMarginUs = 80;  // margin when DQ's short quantum is the spin's period (#96142)
volatile long g_dsLate = 0;   // DQ mode: timer woke after the quantum had already run out
int64_t g_qpcFreqDs = 0;
volatile long g_dsSkipped = 0;    // #169686: wait shorter than the timer's learned wake overshoot -> spun, not slept
volatile long g_dsProbes = 0;     // #169686: calibration sleeps (<= 1/s) while skipping
volatile long g_dsOvershootUs = 0; // #169686: learned wake overshoot (EWMA)
constexpr uint32_t kRvaEngineTimer = 0x45BA780;  // DS: engine timer object (+12h QPC mode byte, +18h frequency)

void LoadW3(const ef::LoadCtx& c) {
    set.w3 = c.num(L"Patches", L"W3", set.w3);
    set.w3WineSleep = c.num(L"Patches", L"W3WineSleep", set.w3WineSleep);
    set.w3Ms = std::clamp(c.autoNum(L"Tuning", L"W3_TimeoutMs", set.w3Ms, 3, 1, "Wine: pump poll 3 ms instead of 1 (notes/cpu-hotspots-ally.md row 4); Windows keeps 1"), 0, 16);
}
void LoadR1(const ef::LoadCtx& c) {
    set.r1 = c.autoNum(L"Patches", L"R1", set.r1, patchdef::SpinCutAuto(L"R1", true), patchdef::SpinCutAuto(L"R1", false),
                       "Wine: render-begin latency poll becomes a timed wait (#169134); Windows: stock poll");
    set.r1Ms = std::clamp(c.num(L"Tuning", L"R1_TimeoutMs", set.r1Ms), 0, 16);
}
void LoadL1(const ef::LoadCtx& c) {
    set.l1 = c.num(L"Patches", L"L1", set.l1);
    set.l1OnWine = c.autoNum(L"Patches", L"L1OnWine", set.l1OnWine, patchdef::SpinCutAuto(L"L1OnWine", true), patchdef::SpinCutAuto(L"L1OnWine", false),
                             "Wine: L1/DS high-resolution timer sleeps (#169134); Windows: not read");
    set.l1MarginUs = std::clamp(c.num(L"Tuning", L"L1_MarginUs", set.l1MarginUs), 200, 20000);
    set.l1MinUs = std::clamp(c.num(L"Tuning", L"L1_MinSleepUs", set.l1MinUs), 0, 20000);
}
void LoadF1(const ef::LoadCtx& c) {
    set.fg = c.num(L"Patches", L"FG", set.fg);
    set.fgOnWine = c.autoNum(L"Patches", L"FGOnWine", set.fgOnWine, patchdef::SpinCutAuto(L"FGOnWine", true), patchdef::SpinCutAuto(L"FGOnWine", false),
                             "Wine: F1 presenter timer sleep instead of a QPC spin (#169134); Windows: not read");
    set.fgTrim = c.num(L"Perf", L"FgSpinTrim", set.fgTrim) ? 1 : 0;      // #189943 startup-only
    set.fgTrimFloorUs = std::clamp(c.num(L"Tuning", L"FgSpinTrim_FloorUs", set.fgTrimFloorUs), 50, 2000);
    set.fgTrimGuardUs = std::clamp(c.num(L"Tuning", L"FgSpinTrim_GuardUs", set.fgTrimGuardUs), 50, 2000);
}
void LoadDs(const ef::LoadCtx& c) {
    // One-time versioned default (#96048): installs updated from <=1.8.13 keep the old shipped DS = 0 in their ini. Flip an
    // explicit 0 to 1 once, then stamp DSDefaultV = 1 so a later manual DS = 0 sticks.
    if (c.num(L"Patches", L"DSDefaultV", 0) < 1) {
        if (patchdef::PatchIniInt(L"DS", 1, c.iniPath) == 0) WritePrivateProfileStringW(L"Patches", L"DS", L"1", c.iniPath);
        WritePrivateProfileStringW(L"Patches", L"DSDefaultV", L"1", c.iniPath);
    }
    set.ds = c.num(L"Patches", L"DS", set.ds);
    set.dsMarginUs = std::clamp(c.num(L"Tuning", L"DS_MarginUs", set.dsMarginUs), 50, 900);
    set.dsDqMarginUs = std::clamp(c.num(L"Tuning", L"DS_DqMarginUs", set.dsDqMarginUs), 20, 150);
    set.dsAdaptiveWake = c.num(L"Tuning", L"DS_AdaptiveWake", set.dsAdaptiveWake) ? 1 : 0;
}

// W3: message pump. Always installed; W3 = 0 leaves the stock pump (the hook checks g_w3Enable).
void InstallW3(const ef::InstallCtx& c) {
    Log = c.log;
    auto v = c.sites("W3");
    bool ok = c.allFound(v) && c.nearPage;
    if (ok) {
        uint8_t* a = v[0]->addr;  // FF 15 disp32
        auto slot = reinterpret_cast<PeekMessageA_t*>(a + 6 + *(int32_t*)(a + 2));
        ok = c.inModule((uintptr_t)slot) && *slot != nullptr;
        if (ok) {
            g_peekSlot = slot;
            g_w3Ms = (DWORD)set.w3Ms;
            g_w3Enable = set.w3 ? 1 : 0;
        } else {
            Log("W3: IAT slot looks wrong - skipped");
            PSkip_Off("EngineFix", "W3", "W3");  // #163749
        }
    }
    s_w3Done = c.run("W3", v, ok);
}
// R1: render-begin wait (two sites). R1=0 still installs the hook with timeout 0 (stock poll) so the menu row is live.
void InstallR1(const ef::InstallCtx& c) {
    auto v = c.sites("R1");
    bool ok = c.allFound(v) && c.nearPage;
    if (ok) reinterpret_cast<ef::NearData*>(c.nearPage)->r1Timeout = set.r1 ? (uint32_t)set.r1Ms : 0;
    s_near = reinterpret_cast<ef::NearData*>(c.nearPage);
    s_r1Done = c.run("R1", v, ok);
}
void InstallW3Wine(const ef::InstallCtx& c) {
    if (c.wineVersion) Log("running under Wine/Proton %s", c.wineVersion);
    if (c.wineVersion && g_w3Enable && set.w3WineSleep) {
        g_w3UseSleep = 1;
        Log("W3: Wine/Proton -> empty-queue wait is Sleep(%lu ms) (Wine returns from MsgWaitForMultipleObjectsEx at once)",
            g_w3Ms ? g_w3Ms : 1);
    }
}
// L1: frame limiter. Under Wine/Proton the high-resolution timer flag may be accepted but not honoured, which
// would make the limiter overshoot - so L1 stays off there unless L1OnWine=1.
void InstallL1(const ef::InstallCtx& c) {
    if (c.wineVersion && !set.l1OnWine) { Log("L1: skipped under Wine/Proton (set [Patches] L1OnWine=1 to try it)"); s_l1State = efrows::FixState::WineSkipped; }
    else {
        auto v = c.sites("L1");
        bool ok = c.allFound(v) && c.nearPage;
        if (ok) {
            g_l1Timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
            if (!g_l1Timer) {
                Log("L1: high-resolution waitable timer not supported here (older Windows / Wine-Proton?) - L1 skipped, stock limiter kept");
                ok = false;
            }
        }
        if (ok) {
            uint8_t* a = v[0]->addr;  // 33 D2 48 8B CE E8 rel32
            uintptr_t callee = (uintptr_t)(a + 10 + *(int32_t*)(a + 6));
            ok = c.inModule(callee);
            if (!ok) PSkip_Off("EngineFix", "L1", "L1");  // #163749: call target outside the module (L1: SKIPPED below)
            if (ok) {
                l1_callee = callee;
                g_l1MarginUs = (uint64_t)set.l1MarginUs;
                g_l1MinUs = (uint64_t)set.l1MinUs;
                g_l1Enable = set.l1 ? 1 : 0;
            }
        }
        s_l1State = c.run("L1", v, ok) ? efrows::FixState::On : efrows::FixState::Failed;
    }
}
// F1: FSR frame-generation presenter pacing wait (only runs with FSR frame generation on). Same timer caveat
// under Wine/Proton as L1. The hook stays in when FG=0; g_fgEnable is the switch.
void InstallF1(const ef::InstallCtx& c) {
    if (c.wineVersion && !set.fgOnWine) { Log("F1: skipped under Wine/Proton (set [Patches] FGOnWine=1 to try it)"); s_f1State = efrows::FixState::WineSkipped; }
    else {
        auto v = c.sites("FG");
        bool ok = c.allFound(v) && c.nearPage;
        if (ok) {
            uint8_t* a = v[0]->addr;  // E8 rel32 -> the stock waitUntil(QPC): push rbx; ...; QueryPerformanceCounter loop
            uintptr_t callee = (uintptr_t)(a + 5 + *(int32_t*)(a + 1));
            ok = c.inModule(callee);
            if (!ok) {
                Log("F1: call target outside the module - skipped");
                PSkip_Off("EngineFix", "F1", "FG");  // #163749
            }
        }
        if (ok) {
            g_fgTimer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
            LARGE_INTEGER f;
            QueryPerformanceFrequency(&f);
            g_qpcFreq = f.QuadPart;
            if (!g_fgTimer || g_qpcFreq <= 0) {
                Log("F1: high-resolution waitable timer not supported here - F1 skipped, stock wait kept");
                ok = false;
            } else {
                g_fgMarginTicks = (int64_t)set.l1MarginUs * g_qpcFreq / 1000000;
                g_fgThreshTicks = (int64_t)(set.l1MarginUs + set.l1MinUs) * g_qpcFreq / 1000000;
                g_fgMinTicks = (int64_t)set.l1MinUs * g_qpcFreq / 1000000;
                g_fgTrim.Init(g_fgMarginTicks, (int64_t)set.fgTrimFloorUs * g_qpcFreq / 1000000,
                              (int64_t)set.fgTrimGuardUs * g_qpcFreq / 1000000);
                g_fgTrimOn = set.fgTrim != 0;
                g_fgEnable = set.fg ? 1 : 0;
                Log("FgSpinTrim: %s (F1 spin margin adapts to the timer's measured lateness, floor %d us, guard %d us, ceiling %d us)",
                    g_fgTrimOn ? "ON" : "off (fixed margin)", set.fgTrimFloorUs, set.fgTrimGuardUs, set.l1MarginUs);
            }
        }
        s_f1State = c.run("F1", v, ok) ? efrows::FixState::On : efrows::FixState::Failed;
    }
}
// DS: the main loop's 1 ms retry spin sleeps on its own high-resolution timer (needs L1: the timer is proven usable
// on this system only when L1 is installed - under Proton that means L1OnWine = 1)
void InstallDs(const ef::InstallCtx& c) {
    if (set.ds && s_l1State != efrows::FixState::On)
        Log("DS: needs L1 installed (high-resolution timer; under Proton set L1OnWine = 1) - skipped");
    s_dsDone = c.group("DS", set.ds != 0 && s_l1State == efrows::FixState::On, [&]() {
        if (!c.gameAddr(kRvaEngineTimer, g_dsTimerSlot, "DS", nullptr)) return false;  // DsQpc reads [slot]+18h
        g_dsTimer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        if (!g_dsTimer) { Log("DS: high-resolution waitable timer not available"); return false; }
        g_dsMarginUs = set.dsMarginUs;
        g_dsDqMarginUs = set.dsDqMarginUs;
        g_dsAdaptiveWake = set.dsAdaptiveWake != 0;
        g_qpcFreqDs = c.qpcFreq;
        g_dsEnable = set.ds == 1 ? 1u : 0u;
        return true;
    });
    if (s_dsDone) Log("DS: 1 ms retry spin of the main loop (1A74BDA) sleeps on a timer, margin %d us (switch %s)", set.dsMarginUs,
                      g_dsEnable ? "ON" : "off");
}

void TickF1(unsigned sec) {
    if (g_fgTimer && sec % 30 == 0) {  // #189943 F1 pacing spin (FSR frame generation only)
        // #190466: raises/lowers/overshoots are per 30 s like the other numbers (they were totals since boot, which read as a
        // runaway: 8 -> 124 -> 197 was 8, 116, 73 per 30 s)
        static int64_t pS = 0, pW = 0;
        static uint64_t pR = 0, pL = 0, pO = 0;
        const int64_t sp = g_fgSpinTicks, pw = g_fgPaceWaits;
        const uint64_t r = g_fgTrim.raises, l = g_fgTrim.lowers, o = g_fgTrim.overshoots;
        if (pw != pW)
            Log("stats F1: per 30 s pacing waits %lld, spun %.1f ms/s (%.3f core), margin %.0f us (trim %s; raises %llu lowers %llu overshoots %llu)",
                (long long)(pw - pW), (double)(sp - pS) * 1e3 / (double)g_qpcFreq / 30.0, (double)(sp - pS) / (double)g_qpcFreq / 30.0,
                (double)(g_fgTrimOn ? g_fgTrim.margin : g_fgMarginTicks) * 1e6 / (double)g_qpcFreq, g_fgTrimOn ? "ON" : "off",
                (unsigned long long)(r - pR), (unsigned long long)(l - pL), (unsigned long long)(o - pO));
        pS = sp; pW = pw; pR = r; pL = l; pO = o;
    }
}
void TickDs(unsigned sec) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    if (s_dsDone && sec % 30 == 0) {
        static long pW = 0;
        static long long pT = 0;
        const long w = g_dsWaits;
        const long long tk = g_dsTicks;
        static long pL = 0;
        const long late = g_dsLate;
        static long pS = 0, pR = 0;
        const long sk = g_dsSkipped, pr = g_dsProbes;
        Log("stats/s DS: retry-spin timer sleeps %ld, avg %.0f us, late wakes (past the DQ quantum) %ld/30s, skipped (timer too coarse) %ld/s, probes %ld/30s, wake overshoot %ld us (switch %s)", (w - pW) / 30,
            w > pW ? (double)(tk - pT) * 1e6 / (double)f.QuadPart / (double)(w - pW) : 0.0, late - pL, (sk - pS) / 30, pr - pR,
            (long)g_dsOvershootUs, g_dsEnable ? "ON" : "off");
        pW = w; pT = tk; pL = late; pS = sk; pR = pr;
    }
}

LONG g_prevW3 = 0, g_prevL1 = 0, g_prevF1 = 0;  // counts at the last "stats/s" line
void StatsW3(char* out, size_t cap) {
    const LONG n = g_w3Count;
    snprintf(out, cap, "W3 waits %ld (%s)", (n - g_prevW3) / 30, g_w3UseSleep ? "Sleep" : "MsgWait");
    g_prevW3 = n;
}
void StatsL1(char* out, size_t cap) {
    const LONG n = g_l1Count;
    snprintf(out, cap, "L1 timer sleeps %ld", (n - g_prevL1) / 30);
    g_prevL1 = n;
}
void StatsF1(char* out, size_t cap) {
    const LONG n = g_fgCount;
    snprintf(out, cap, "F1 timer sleeps %ld", (n - g_prevF1) / 30);
    g_prevF1 = n;
}

const ef::SwitchRow kDsRow = {"DS", &set.ds, &s_dsDone, &g_dsEnable};
}  // namespace

efrows::FixState L1State() { return s_l1State; }
efrows::FixState F1State() { return s_f1State; }
void FillRows(efrows::RowHost& h) {
    if (s_w3Done) {
        h.w3Enable = &g_w3Enable;
        h.w3UseSleep = &g_w3UseSleep;
    }
    if (s_r1Done) {
        h.r1Timeout = &s_near->r1Timeout;
        h.r1Default = (uint32_t)set.r1Ms;
    }
    if (s_l1State == efrows::FixState::On) h.l1Enable = &g_l1Enable;
    if (s_f1State == efrows::FixState::On) h.fgEnable = &g_fgEnable;
    h.l1 = s_l1State;
    h.f1 = s_f1State;
    h.w3Count = &g_w3Count;
    h.l1Count = &g_l1Count;
    h.fgCount = &g_fgCount;
    h.l1OnWine = set.l1OnWine;
    h.fgOnWine = set.fgOnWine;
    h.dsWaits = &g_dsWaits;
}
void StatsBegin() { g_prevW3 = g_w3Count; g_prevL1 = g_l1Count; g_prevF1 = g_fgCount; }

const ef::Feature kW3 = {"W3", &LoadW3, &InstallW3, nullptr, &StatsW3};
const ef::Feature kR1 = {"R1", &LoadR1, &InstallR1};
const ef::Feature kW3Wine = {"W3Wine", nullptr, &InstallW3Wine};
const ef::Feature kL1 = {"L1", &LoadL1, &InstallL1, nullptr, &StatsL1};
const ef::Feature kF1 = {"F1", &LoadF1, &InstallF1, &TickF1, &StatsF1};
const ef::Feature kDS = {"DS", &LoadDs, &InstallDs, &TickDs, nullptr, nullptr, &kDsRow, 1};

// ---- W3: PeekMessageA, and when the queue was empty, block until input or W3_TimeoutMs ---------------------------
extern "C" BOOL WINAPI hookPeek(LPMSG msg, HWND wnd, UINT fmin, UINT fmax, UINT remove) {
    BOOL r = (*g_peekSlot)(msg, wnd, fmin, fmax, remove);
    if (!r && g_w3Enable) {
        const int64_t ht0 = diag::WaitsOn() ? diag::Now() : 0;
        if (g_w3UseSleep)
            Sleep(g_w3Ms ? g_w3Ms : 1);  // Wine: ~1 kHz cap; window messages are picked up on the next Peek
        else
            MsgWaitForMultipleObjectsEx(0, nullptr, g_w3Ms, 0x4FF /* QS_ALLINPUT (Win7-era mask, as in the script) */,
                                        MWMO_INPUTAVAILABLE);
        if (ht0) diag::NoteWait(N3PB_W3, ht0, diag::Now());
        InterlockedIncrement(&g_w3Count);
    }
    return r;
}

// ---- L1: sleep on a high-resolution waitable timer until (deadline - margin) when enough slack is left ------------
extern "C" int L1Wait(uint64_t now, uint64_t last, uint64_t ticksPerFrame, uint64_t freq) {
    if (!g_l1Enable || freq == 0) return 0;
    const uint64_t elapsed = now - last;  // caller guarantees now > last
    if (ticksPerFrame <= elapsed) return 0;
    const uint64_t remaining = ticksPerFrame - elapsed;
    uint64_t hi;
    uint64_t rem;
    uint64_t lo = _umul128(g_l1MarginUs + g_l1MinUs, freq, &hi);
    const uint64_t thresh = _udiv128(hi, lo, 1000000ull, &rem);
    if (remaining <= thresh) return 0;
    lo = _umul128(g_l1MarginUs, freq, &hi);
    const uint64_t margin = _udiv128(hi, lo, 1000000ull, &rem);
    const uint64_t sleepTicks = remaining - margin;
    lo = _umul128(sleepTicks, 10000000ull, &hi);
    if (hi >= freq) return 0;  // absurd interval, don't sleep
    const uint64_t units100ns = _udiv128(hi, lo, freq, &rem);
    LARGE_INTEGER due;
    due.QuadPart = -(LONGLONG)units100ns;
    if (!SetWaitableTimer(g_l1Timer, &due, 0, nullptr, nullptr, FALSE)) {
        g_l1Enable = 0;  // timer unusable: stock limiter from now on (as the script's cave did)
        return 0;
    }
    const int64_t ht0 = diag::WaitsOn() ? diag::Now() : 0;
    WaitForSingleObject(g_l1Timer, 100);
    if (ht0) diag::NoteWait(N3PB_L1, ht0, diag::Now());
    InterlockedIncrement(&g_l1Count);
    return 1;
}

// ---- F1: replaces the FSR presenter's waitUntil(t) = `do QueryPerformanceCounter(&now) while (now < t)` -----------
// Sleeps on a high-resolution waitable timer until (t - margin) when enough time is left, then spins the rest
// exactly like the original, so frame-generation pacing accuracy is unchanged.
extern "C" void fgWait(int64_t target) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (now.QuadPart >= target) return;  // stock loop: one QPC read, no wait
    const bool trim = g_fgTrimOn;
    const int64_t margin = trim ? g_fgTrim.margin : g_fgMarginTicks;
    const int64_t thresh = trim ? margin + g_fgMinTicks : g_fgThreshTicks;
    int64_t spinFrom = now.QuadPart;
    if (g_fgEnable && target - now.QuadPart > thresh && target - now.QuadPart < g_qpcFreq) {
        const int64_t sleepTicks = target - now.QuadPart - margin;
        LARGE_INTEGER due;
        due.QuadPart = -(sleepTicks * 10000000 / g_qpcFreq);  // relative, 100 ns units (sleepTicks < ~1 s here)
        if (SetWaitableTimer(g_fgTimer, &due, 0, nullptr, nullptr, FALSE)) {
            const int64_t ht0 = diag::WaitsOn() ? diag::Now() : 0;
            WaitForSingleObject(g_fgTimer, 100);
            if (ht0) diag::NoteWait(N3PB_F1, ht0, diag::Now());
            InterlockedIncrement(&g_fgCount);
            LARGE_INTEGER w;
            QueryPerformanceCounter(&w);
            spinFrom = w.QuadPart;
            if (trim) g_fgTrim.Note(w.QuadPart - (now.QuadPart + sleepTicks), w.QuadPart >= target);
        } else {
            g_fgEnable = 0;  // timer unusable: plain spin from now on
        }
    }
    do QueryPerformanceCounter(&now);
    while (now.QuadPart < target);
    g_fgSpinTicks += now.QuadPart > spinFrom ? now.QuadPart - spinFrom : 0;  // presenter thread only
    ++g_fgPaceWaits;
}

// ---- DS (1.6.0): replaces the QueryPerformanceCounter call of the main loop's 1 ms retry spin (1A74BDA). Reads the
// clock as before; when switched on and more than 200 us of the millisecond (minus DS_MarginUs) is left, it first
// sleeps on its own high-resolution timer and reads the clock again. The spin's exit test is the game's, unchanged.
extern "C" BOOL DsQpc(LARGE_INTEGER* now, int64_t start) {
    QueryPerformanceCounter(now);
    if (!g_dsEnable || !g_dsTimer || !g_qpcFreqDs) return TRUE;
    const LONG tid = (LONG)GetCurrentThreadId();
    if (g_dsTid != tid) {  // one thread only ([App]Game): the timer object is not shared
        if (g_dsTid || InterlockedCompareExchange(&g_dsTid, tid, 0) != 0) return TRUE;
    }
    if (!g_dsTimerSlot) return TRUE;  // #194914: engine timer global not found on this build (DS prep refuses it too)
    uint8_t* tm = *reinterpret_cast<uint8_t* volatile*>((uintptr_t)g_dsTimerSlot);  // g_base + Grva(kRvaEngineTimer)
    if (!tm) return TRUE;
    const int64_t freq = *reinterpret_cast<volatile int64_t*>(tm + 0x18);  // the spin divides by this
    const int64_t elapsed = now->QuadPart - start;
    if (freq <= 0 || elapsed < 0) return TRUE;
    const int64_t qUs = drawprep::DqQuantumUs();  // 1.7.32: DQ on -> the spin's quantum is DQ_QuantumUs, not 1 ms
    // DQ on: the quantum is short (200 us), so the 150 us margin left nothing to sleep (#96130: DS never slept, DQ spun a core).
    // Use the smaller DQ margin and a 30 us floor; late wakes are counted so DQ's pacing can be checked.
    const int64_t marginUs = qUs ? std::min<int64_t>(g_dsDqMarginUs, qUs / 2) : g_dsMarginUs;
    const int64_t left = (qUs ? freq * qUs / 1000000 : freq / 1000) - elapsed - freq * marginUs / 1000000;  // engine ticks
    if (left <= (qUs ? freq / 33333 : freq / 5000)) return TRUE;
    // #169686: the timer wakes late (~0.5 ms on Windows); sleep only when the wait is longer than the learned overshoot,
    // shortened by it, else return to the spin (DQ polls at its quantum as designed). src/dswake.h, tests/dswake_test.cpp.
    // #169820: DS_AdaptiveWake is off by default (Main PC 12-03: late wakes ~10,500 -> 27 per 30 s, but no fps gain
    // and [App]Game spins on QPC instead of idling); 0 keeps the old fixed-length sleep below.
    static dswake::State s_wake;  // one thread only (g_dsTid)
    const int64_t qf = g_qpcFreqDs;
    LARGE_INTEGER due;
    int64_t reqUs = 0, nowUs = 0;
    bool probe = false;
    if (g_dsAdaptiveWake) {
        nowUs = now->QuadPart / qf * 1000000 + now->QuadPart % qf * 1000000 / qf;
        reqUs = dswake::Plan(s_wake, left * 1000000 / freq, nowUs, &probe);
        if (reqUs <= 0) { InterlockedIncrement(&g_dsSkipped); return TRUE; }
        due.QuadPart = -(reqUs * 10);
    } else {
        const int64_t leftQpc = left * qf / freq;
        due.QuadPart = -(leftQpc * 10000000 / qf);
        if (due.QuadPart >= 0) return TRUE;
    }
    if (!SetWaitableTimer(g_dsTimer, &due, 0, nullptr, nullptr, FALSE)) return TRUE;
    WaitForSingleObject(g_dsTimer, 2);
    const int64_t before = now->QuadPart;
    QueryPerformanceCounter(now);
    if (g_dsAdaptiveWake) {
        dswake::Learn(s_wake, reqUs, (now->QuadPart - before) * 1000000 / qf, nowUs + (now->QuadPart - before) * 1000000 / qf);
        g_dsOvershootUs = (long)s_wake.overshootUs;
        if (probe) InterlockedIncrement(&g_dsProbes);
    }
    InterlockedIncrement(&g_dsWaits);
    InterlockedAdd64(&g_dsTicks, now->QuadPart - before);
    if (qUs && (now->QuadPart - start) * 1000000 > (int64_t)g_qpcFreqDs * qUs) InterlockedIncrement(&g_dsLate);
    diag::NoteWait(N3PB_DS, before, now->QuadPart);
    return TRUE;
}

}  // namespace framewaits
