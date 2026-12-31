// charhelp.cpp - CharHelpWait ([Perf] CharHelpWait, default 0). See charhelp.h.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../shared/gamerva.h"

#include <cstdint>
#include <cstring>

#include "charhelp.h"
#include "charhelp_calc.h"
#include "charhelp_sites.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off
#include "../shared/freeze_guard.h"

namespace charhelp {
namespace {

using JoinFn = void(__fastcall*)(uint8_t* mgr, uint8_t* group);
using HelpStepFn = void(__fastcall*)(void* pool, uint8_t* group, uint8_t* flag, int mode);

void (*g_log)(const char*, ...) = nullptr;
JoinFn g_join = nullptr;
HelpStepFn g_step = nullptr;
uint8_t* g_page = nullptr;
MgrFields g_mgr = kMgrNew;
bool g_installed = false;
uint32_t g_limitUs = 400;
double g_ticksPerUs = 10.0;
volatile LONG64 g_joins = 0, g_helped = 0, g_setByHelp = 0, g_timeouts = 0, g_steps = 0, g_helpUs = 0, g_skipped = 0;
volatile LONG64 g_overJoins = 0;  // #170748: joins whose help ran > limit + 300 us (one job step overran the limit)
volatile LONG g_maxUs = 0;        // #170748: longest help per join since the last CHARHELP line (Watch swaps it to 0)

bool Match(uintptr_t at, const uint16_t* pat, size_t n) { return MatchBytes((const uint8_t*)at, pat, n); }

// Called instead of 90CA90 at 39EE4B (Scheduler0 only: 39EE34 is its sole caller). Same arguments, same stock join after.
void __fastcall HelpThenJoin(uint8_t* mgr, uint8_t* group) {
    InterlockedIncrement64(&g_joins);
    if (mgr && group && *(volatile uint8_t*)(mgr + g_mgr.kicked)) {
        const volatile uint8_t* signalled = mgr + g_mgr.event + kSignalledOff;
        void* pool = *(void* const volatile*)(group + 8);
        if (pool) {
            uint8_t flag = 1;  // JobGroupWait keeps one flag byte (1) across its steps
            LARGE_INTEGER t0;
            QueryPerformanceCounter(&t0);
            const LoopResult r = HelpUntilSet(
                [&] { return *signalled != 0; }, [&] { g_step(pool, group, &flag, 0); },
                [&] {
                    LARGE_INTEGER t;
                    QueryPerformanceCounter(&t);
                    return (uint32_t)((t.QuadPart - t0.QuadPart) / g_ticksPerUs);
                },
                g_limitUs, 1u << 20);
            LARGE_INTEGER t1;
            QueryPerformanceCounter(&t1);
            InterlockedIncrement64(&g_helped);
            InterlockedExchangeAdd64(&g_steps, r.steps);
            const LONG64 us = (LONG64)((t1.QuadPart - t0.QuadPart) / g_ticksPerUs);
            InterlockedExchangeAdd64(&g_helpUs, us);
            const LONG cus = us > 0x7FFFFFFF ? 0x7FFFFFFF : (LONG)us;
            for (LONG m = g_maxUs; cus > m;) {
                const LONG seen = InterlockedCompareExchange(&g_maxUs, cus, m);
                if (seen == m) break;
                m = seen;
            }
            if (us > (LONG64)g_limitUs + 300) InterlockedIncrement64(&g_overJoins);
            if (r.eventSet && r.steps) InterlockedIncrement64(&g_setByHelp);
            if (r.timedOut) InterlockedIncrement64(&g_timeouts);
        }
    } else {
        InterlockedIncrement64(&g_skipped);
    }
    g_join(mgr, group);
}

uintptr_t CallTarget(uintptr_t site) {
    const uint8_t* p = (const uint8_t*)site;
    if (p[0] != 0xE8) return 0;
    int32_t rel;
    memcpy(&rel, p + 1, 4);
    return site + 5 + (intptr_t)rel;
}

uint8_t* AllocIn(uintptr_t from, uintptr_t to, size_t size) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t gr = si.dwAllocationGranularity;
    MEMORY_BASIC_INFORMATION mbi;
    for (uintptr_t a = (from + gr - 1) & ~(gr - 1); a < to;) {
        if (!VirtualQuery((void*)a, &mbi, sizeof(mbi))) break;
        const uintptr_t rb = (uintptr_t)mbi.BaseAddress, re = rb + mbi.RegionSize;
        if (mbi.State == MEM_FREE) {
            const uintptr_t c = (rb + gr - 1) & ~(gr - 1);
            if (c >= from && c + size <= re && c + size <= to)
                if (void* p = VirtualAlloc((void*)c, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return (uint8_t*)p;
        }
        if (re <= a) break;
        a = re;
    }
    return nullptr;
}
uint8_t* AllocNear(uintptr_t lo, uintptr_t hi, size_t size) {
    const uintptr_t reach = 0x7FF00000ull - (hi - lo);
    if (uint8_t* p = AllocIn(hi, hi + reach, size)) return p;
    return AllocIn(lo > reach + 0x10000 ? lo - reach : 0x10000, lo, size);
}

// 5-byte call rel32 in one interlocked compare-exchange (8 or 16 bytes wide). Instruction boundaries stay as they were: a
// thread inside 90CA90 at that moment returns to 39EE50 as stock.
bool Retarget(uintptr_t site, uintptr_t to) {
    const intptr_t d = (intptr_t)to - (intptr_t)(site + 5);
    if (d < INT32_MIN || d > INT32_MAX) return false;
    uint8_t nb[5] = {0xE8, 0, 0, 0, 0};
    const int32_t rel = (int32_t)d;
    memcpy(nb + 1, &rel, 4);
    const uintptr_t w8 = site & ~uintptr_t(7), w16 = site & ~uintptr_t(15);
    const bool fit8 = site + 5 <= w8 + 8;
    if (!fit8 && site + 5 > w16 + 16) return false;
    void* win = fit8 ? (void*)w8 : (void*)w16;
    const size_t wlen = fit8 ? 8 : 16;
    codepatch::PageUnlock page(win, wlen);
    if (!page) return false;
    bool ok;
    if (fit8) {
        volatile LONG64* q = (volatile LONG64*)w8;
        const LONG64 cur = *q;
        LONG64 nw = cur;
        memcpy((uint8_t*)&nw + (site - w8), nb, 5);
        ok = InterlockedCompareExchange64(q, nw, cur) == cur;
    } else {
        volatile LONG64* q = (volatile LONG64*)w16;
        alignas(16) LONG64 cur[2] = {q[0], q[1]};
        LONG64 nw[2] = {cur[0], cur[1]};
        memcpy((uint8_t*)nw + (site - w16), nb, 5);
        ok = _InterlockedCompareExchange128(q, nw[1], nw[0], cur) != 0;
    }
    page.Close();
    FlushInstructionCache(GetCurrentProcess(), win, wlen);
    return ok;
}


// once a minute: joins, how many the help loop ended with the event set, steps and help time per join, time-outs, the
// longest help of one join and how many joins helped longer than limit + 300 us
DWORD WINAPI Watch(void*) {
    LONG64 lj = 0, lh = 0, ls = 0, lt = 0, lst = 0, lus = 0, lo = 0;
    for (;;) {
        Sleep(60000);
        const LONG64 j = g_joins, h = g_helped, s = g_setByHelp, t = g_timeouts, st = g_steps, us = g_helpUs, o = g_overJoins;
        const LONG mx = InterlockedExchange(&g_maxUs, 0);
        const LONG64 dj = j - lj, dh = h - lh;
        if (dj > 0)
            g_log("CHARHELP: 60 s: %lld joins (%.1f/s), %lld helped, %lld ended with the phase-6 event set after >= 1 step "
                  "(%.0f %%), %.1f steps/join, %.1f us help/join, max %ld us, %lld joins > %u us, %lld time-outs (limit %u us)",
                  dj, dj / 60.0, dh, s - ls, dh ? 100.0 * (s - ls) / dh : 0.0, dh ? (double)(st - lst) / dh : 0.0,
                  dh ? (double)(us - lus) / dh : 0.0, (long)mx, o - lo, g_limitUs + 300, t - lt, g_limitUs);
        lj = j; lh = h; ls = s; lt = t; lst = st; lus = us; lo = o;
    }
}

}  // namespace

bool Installed() { return g_installed; }

void Start(const StartInfo& info) {
    g_log = info.log;
    if (!g_log || !info.base || !info.iniPath || g_installed) return;
    const int want = (int)GetPrivateProfileIntW(L"Perf", L"CharHelpWait", 0, info.iniPath);
    if (want != 1) {
        g_log("CHARHELP: off ([Perf] CharHelpWait = %d) - character phase-6 join 90CA90 sleeps as stock", want);
        return;
    }
    int lim = (int)GetPrivateProfileIntW(L"Perf", L"CharHelpWaitUs", 400, info.iniPath);
    g_limitUs = lim < 0 ? 0u : lim > 5000 ? 5000u : (uint32_t)lim;
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    g_ticksPerUs = f.QuadPart / 1e6;
    const uintptr_t b = info.base;
    const uintptr_t caller = b + Grva(kCallerFn), callAt = caller + (kCallAt - kCallerFn), join = b + Grva(kJoin),
                    ev = b + Grva(kEventWait), p5 = b + Grva(kPhase5Join), gw = b + Grva(kGroupWait),
                    step = b + Grva(kHelpStep);
    bool ok = Grva(kCallerFn) && Grva(kJoin) && Grva(kEventWait) && Grva(kPhase5Join) &&
              Grva(kGroupWait) && Grva(kHelpStep);
    ok = ok && Match(caller, kCallerBytes, sizeof kCallerBytes / 2) && CallTarget(callAt) == join;
    const MgrFields* mgr = ok ? MgrOf((const uint8_t*)join, (const uint8_t*)p5) : nullptr;
    ok = ok && mgr && CallTarget(join + kJoinCallOff) == ev;
    ok = ok && CallTarget(p5 + kPhase5CallOff) == gw;
    ok = ok && MatchGroupWait((const uint8_t*)gw) && CallTarget(gw + kGroupWaitCallOff) == step;
    ok = ok && Match(step, kHelpStepBytes, sizeof kHelpStepBytes / 2);
    if (!ok) {
        g_log("CHARHELP: not installed (character join / job-wait code bytes differ - another patch or build)");
        PSkip_Off("EngineFix", "CHARHELP", "CharHelpWait");  // #163749
        return;
    }
    const auto* dos = (const IMAGE_DOS_HEADER*)b;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(b + dos->e_lfanew);
    g_page = AllocNear(b, b + nt->OptionalHeader.SizeOfImage, 4096);
    if (!g_page) {
        g_log("CHARHELP: not installed (no executable page within 2 GB of the image)");
        return;
    }
    // thunk: mov rax, HelpThenJoin ; jmp rax (no stack change: unwinds as a leaf to 39EE50)
    const uintptr_t fn = (uintptr_t)&HelpThenJoin;
    g_page[0] = 0x48;
    g_page[1] = 0xB8;
    memcpy(g_page + 2, &fn, 8);
    g_page[10] = 0xFF;
    g_page[11] = 0xE0;
    FlushInstructionCache(GetCurrentProcess(), g_page, 12);
    g_mgr = *mgr;
    g_join = (JoinFn)join;
    g_step = (HelpStepFn)step;
    if (!Retarget(callAt, (uintptr_t)g_page)) {
        g_log("CHARHELP: not installed (call write failed)");
        return;
    }
    g_installed = true;
    if (HANDLE h = CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr)) CloseHandle(h);
    g_log("CHARHELP: installed - [Perf] CharHelpWait = 1, limit %u us: CharacterUpdateEventJoin (+90CA90, call +39EE4B) "
          "help-runs pool jobs (JobHelpStep +403A0, same group/mode as the phase-5 join +3963A8) until the phase-6 event is "
          "set, then waits as stock",
          g_limitUs);
}

}  // namespace charhelp
