// jobwakes.cpp - see ../shared/ef/jobwakes.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <intrin.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../shared/ef/jobwakes.h"
#include "../Nioh3EngineFix/src/patcher.h"
#include "../shared/pattern_skip.h"
#include "../shared/ef/waitspin.h"

extern "C" {
extern uint32_t wk_rescued;  // wkgate.asm; #183411 head re-check keeps
extern uint32_t ws_enable, ed_enable;
extern uint64_t ws_iatSetEvent, ws_iatWait, ws_ret[3], ed_kickFn, ed_joinFn, ed_kicked, ed_skipped;
extern uint64_t ws_set[48], ws_sleeps, ws_sleepPool[64], ws_chk[32];
extern uint32_t wg_installed;
extern uint64_t j2_res_40E64, j2_skip_40E83, j2_res_3FFFE, j2_skip_40012, j2_res_3F075, j2_skip_3F089;
extern uint64_t j2_res_41659, j2_res_41699;
extern uint32_t ns_pauses, ns_yieldEvery;
extern uint64_t ns_iatSleep, ns_pSwitchToThread;
}

namespace {
// ---- WG (1.6.0): wake gate on the wake-one sites (WS2 48C6B, WS3 48D06) -----------------------------------------
// Per worker (pool slot id x worker index) a state word: kWgWaiting while the worker is inside WgSleep (the wrapper
// around its WaitForSingleObject at 1A6BC35), kWgPending once a counted wake has targeted it in that window. Per pool
// `pending` = number of workers in the pool woken by a counted wake that have not yet left their wait. A wake-one is
// skipped while pending >= WG_MaxPending (and the last counted wake is younger than WG_WindowUs). Proof of "no stalled
// job" in README (WG section) and notes: every pending unit is cleared by the woken worker itself right before it runs
// JobWorkerRunUntilIdle over the whole pool, and that clear is ordered after the skipping submitter's push.
constexpr LONG kWgWaiting = 1, kWgPending = 2;
#pragma warning(disable : 4324)  // the per-pool / per-worker states are padded to a cache line on purpose
struct alignas(64) WgPoolState {
    void* volatile owner;          // the pool object this id slot belongs to (first user); another pool -> no gating
    volatile LONG pending;
    LONG pad;
    volatile LONG64 lastTsc;       // rdtsc of the last counted wake
};
struct alignas(64) WgWorkerState {
    volatile LONG st;
};
WgPoolState g_wgPool[64];
WgWorkerState g_wgWorker[64][64];
volatile uint32_t g_wgEnable = 0;
LONG g_wgMax = 1;
uint64_t g_wgWindowTsc = 0;
volatile LONG64 g_wgSkipped = 0, g_wgCounted = 0, g_wgStale = 0, g_wgCalls = 0;
}  // namespace

// ---- WG (1.6.0): wake gate. Worker slot layout (v2.02, deps-checked): slot = pool->workers ([pool+10h]) + i*458h,
// [slot] = WorkerThread (+8 event, +10h bit0 "sleeping, wake me"), [slot+440h] = pool, [pool+34h] = pool id.
namespace {
bool WgIndex(uint8_t* slot, uint8_t* pool, int& p, int& i) {
    if (!slot || !pool || *reinterpret_cast<uint8_t* volatile*>(slot + 0x440) != pool) return false;
    uint8_t* base = *reinterpret_cast<uint8_t* volatile*>(pool + 0x10);
    if (!base || slot < base) return false;
    const uintptr_t d = (uintptr_t)(slot - base);
    if (d % 0x458 || d / 0x458 >= 64) return false;
    const int id = *reinterpret_cast<volatile int*>(pool + 0x34) & 63;
    WgPoolState& ps = g_wgPool[id];
    if (ps.owner != pool) {
        if (ps.owner) return false;  // two pools share an id slot: the second one stays stock (never gated, never counted)
        InterlockedCompareExchangePointer(const_cast<PVOID volatile*>(&ps.owner), pool, nullptr);
        if (ps.owner != pool) return false;
    }
    p = id;
    i = (int)(d / 0x458);
    return true;
}
using SetEvent_t = BOOL(WINAPI*)(HANDLE);
using Wfso_t = DWORD(WINAPI*)(HANDLE, DWORD);
}  // namespace

// Replaces SetEvent at the wake-one sites (the game has just cleared the target's bit0 with a lock cmpxchg). Skip =
// give the target its bit0 back (it is still blocked: no SetEvent was issued) and report success, as the callers expect
// from "a worker is on its way" - which is true: a worker of the same pool was woken and has not yet left its wait.
extern "C" BOOL WgWake(HANDLE ev, uint8_t* slot) {
    const SetEvent_t setEvent = *reinterpret_cast<const SetEvent_t*>(ws_iatSetEvent);  // chained hooks stay in the path
    int p, i;
    uint8_t* pool = slot ? *reinterpret_cast<uint8_t* volatile*>(slot + 0x440) : nullptr;
    if (!WgIndex(slot, pool, p, i)) return setEvent(ev);
    WgPoolState& ps = g_wgPool[p];
    if (g_wgEnable && !(waitspin::autoGate && waitspin::gate.Free())) {  // WG_Auto: with a processor free the wake is worth having
        InterlockedIncrement64(&g_wgCalls);
        // plain load, ordered after the game's lock cmpxchg on the target (and so after the caller's job push)
        if (ps.pending >= g_wgMax) {
            if (__rdtsc() - (uint64_t)ps.lastTsc <= g_wgWindowTsc) {
                if (uint8_t* wt = *reinterpret_cast<uint8_t* volatile*>(slot)) {
                    _InterlockedOr(reinterpret_cast<volatile long*>(wt + 0x10), 1);  // still asleep: "sleeping, wake me" again
                    InterlockedIncrement64(&g_wgSkipped);
                    return TRUE;
                }
            } else {
                InterlockedIncrement64(&g_wgStale);  // the last counted wake is old: behave stock
            }
        }
    }
    // counted wake: only when the target is inside its WgSleep window (so its own exit clears the mark, then it scans)
    volatile LONG* st = &g_wgWorker[p][i].st;
    for (LONG s = *st; (s & kWgWaiting) && !(s & kWgPending); s = *st)
        if (InterlockedCompareExchange(st, s | kWgPending, s) == s) {
            InterlockedIncrement(&ps.pending);
            ps.lastTsc = (LONG64)__rdtsc();
            InterlockedIncrement64(&g_wgCounted);
            break;
        }
    return setEvent(ev);
}

// Replaces WaitForSingleObject in the worker sleep (1A6BC35). Marks the worker "waiting" for the duration of the real
// wait; on return it clears its mark atomically and, if a counted wake had targeted it, takes that unit off the pool's
// pending count - before it goes on to JobWorkerRunUntilIdle (1A6BC48 -> 1A6BC5C).
extern "C" DWORD WgSleep(HANDLE ev, DWORD ms, uint8_t* pool, uint8_t* slot) {
    const Wfso_t wait = *reinterpret_cast<const Wfso_t*>(ws_iatWait);
    int p, i;
    if (!WgIndex(slot, pool, p, i)) return wait(ev, ms);
    volatile LONG* st = &g_wgWorker[p][i].st;
    if (InterlockedExchange(st, kWgWaiting) & kWgPending) InterlockedDecrement(&g_wgPool[p].pending);  // defensive
    const DWORD r = wait(ev, ms);
    if (InterlockedExchange(st, 0) & kWgPending) InterlockedDecrement(&g_wgPool[p].pending);
    return r;
}

// ---- the fixes ------------------------------------------------------------------------------------------------------
namespace {
auto& Log = N3EngineFix_Log;

void WakeStatsLog() {
    static uint64_t pSet[6], pSleeps, pPool[64], pChk[4], pEdK, pEdS;
    static bool init = false;
    uint64_t set[6], pool[64], chk[4];
    for (int i = 0; i < 6; ++i) set[i] = ws_set[i * 8];
    for (int i = 0; i < 64; ++i) pool[i] = ws_sleepPool[i];
    for (int i = 0; i < 4; ++i) chk[i] = ws_chk[i * 8];
    const uint64_t sleeps = ws_sleeps, edK = ed_kicked, edS = ed_skipped;
    if (init) {
        auto r = [](uint64_t a, uint64_t b) { return (unsigned long long)((a - b) / 30); };
        unsigned long long setAll = 0;
        for (int i = 0; i < 6; ++i) setAll += r(set[i], pSet[i]);
        // the five busiest pools
        int idx[64];
        for (int i = 0; i < 64; ++i) idx[i] = i;
        std::sort(idx, idx + 64, [&](int a, int b) { return pool[a] - pPool[a] > pool[b] - pPool[b]; });
        char pools[160] = "";
        size_t o = 0;
        for (int k = 0; k < 5 && pool[idx[k]] != pPool[idx[k]]; ++k)
            o += (size_t)snprintf(pools + o, sizeof(pools) - o, "%s%d:%llu", k ? " " : "", idx[k], r(pool[idx[k]], pPool[idx[k]]));
        const long long wasted = (long long)r(sleeps, pSleeps) - (long long)r(chk[0], pChk[0]);
        Log("stats wakes/s: SetEvent %llu (pop chain 40B0A %llu, task 40D2F %llu, wake-one 48C6B %llu / 48D06 %llu / 48DEC %llu, "
            "forward 48E3C %llu) | worker sleeps %llu (pools id:n %s) | wake checks by caller 3FE14 %llu, 403A0 %llu, "
            "207200 %llu, other %llu | wasted ~ %lld | ED Disp kicks %llu, skipped %llu",
            setAll, r(set[0], pSet[0]), r(set[1], pSet[1]), r(set[2], pSet[2]), r(set[3], pSet[3]), r(set[4], pSet[4]),
            r(set[5], pSet[5]), r(sleeps, pSleeps), pools, r(chk[0], pChk[0]), r(chk[1], pChk[1]), r(chk[2], pChk[2]),
            r(chk[3], pChk[3]), wasted, r(edK, pEdK), r(edS, pEdS));
    }
    init = true;
    memcpy(pSet, set, sizeof(set));
    memcpy(pPool, pool, sizeof(pool));
    memcpy(pChk, chk, sizeof(chk));
    pSleeps = sleeps;
    pEdK = edK;
    pEdS = edS;
}
}  // namespace

namespace jobwakes {

Settings set;

namespace {

using patcher::Item;

// installed this session
bool wkDone = false, s_wsDone = false, s_wgDone = false, s_edDone = false;

// ---- WK
void LoadWK(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.wk = I(L"Patches", L"WK", c.wk);
}
void InstallWK(const ef::InstallCtx& cx) {
    const Settings& cfg = set;
    const auto& collect = cx.sites;
    const auto allFound = cx.allFound;
    uint8_t* const g_near = cx.nearPage;
    const auto& run = cx.run;
    // WK: job-system wake gate (skip the futile "wake one more worker" when no queue of the pool holds work)
    {  // WK=0 still installs the gate so the menu can turn it on; wk_enable 0 is the stock wake
        auto v = collect("WK");
        bool ok = allFound(v) && g_near;
        if (ok) wk_enable = cfg.wk ? 1u : 0u;
        wkDone = run("WK", v, ok);
    }
}
uint32_t s_pKs = 0, s_pKk = 0;  // counts at the last "stats/s" line
void RateWK(char* out, size_t n) {
    static uint32_t s_pRescued = 0;  // #183411: lost wakes the list-head re-check kept (count per 30 s, not /s)
    const uint32_t ks = wk_skipped, kk = wk_kept;
    const uint32_t rescued = wk_rescued;
    snprintf(out, n, "WK wakes kept %u / skipped %u (head re-check kept %u in 30 s)", (kk - s_pKk) / 30, (ks - s_pKs) / 30, rescued - s_pRescued);
    s_pRescued = rescued;
    s_pKs = ks;
    s_pKk = kk;
}

// ---- WS
void LoadWS(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.wakeStats = I(L"Patches", L"WakeStats", c.wakeStats);
}
void InstallWS(const ef::InstallCtx& cx) {
    const Settings& cfg = set;
    const auto& expOn = cx.on;
    const auto& findItem = cx.item;
    const auto InModule = cx.inModule;
    const auto GameAddr = cx.gameAddr;
    // ---- worker wakes (notes\worker-power.md): WS counters (measurement only) and ED EffectDisp empty-list skip
    s_wsDone = expOn("WS", [&]() {
        auto slotOf = [&](const char* id) -> uint8_t* {  // FF 15 disp32 at the site
            uint8_t* a = findItem(id)->addr;
            uint8_t* s = a + 6 + *(int32_t*)(a + 2);
            return InModule((uintptr_t)s) && *(void**)s ? s : nullptr;
        };
        uint8_t* se = slotOf("WS0");
        uint8_t* wt = slotOf("WSs");
        if (!se || !wt) {
            Log("WS: IAT slot looks wrong");
            PSkip_Off("EngineFix", "WS", cfg.wakeStats ? "WakeStats" : "WG");  // #163749
            return false;
        }
        for (const char* id : {"WS2", "WS3", "WS4", "WS5"})
            if (slotOf(id) != se) {
                Log("WS: %s does not call the same SetEvent slot", id);
                PSkip_Off("EngineFix", "WS", cfg.wakeStats ? "WakeStats" : "WG");  // #163749
                return false;
            }
        {
            const char* wsKey = cfg.wakeStats ? "WakeStats" : "WG";  // the 40800 calls in 3FE14 / 403A0 / 207200 (deps-checked)
            uint64_t r0, r1, r2;
            if (!GameAddr(0x3FF5E, r0, "WS", wsKey) || !GameAddr(0x403D7, r1, "WS", wsKey) || !GameAddr(0x20723D, r2, "WS", wsKey)) return false;
            ws_ret[0] = r0, ws_ret[1] = r1, ws_ret[2] = r2;
        }
        ws_iatSetEvent = (uint64_t)(uintptr_t)se;
        ws_iatWait = (uint64_t)(uintptr_t)wt;
        ws_enable = cfg.wakeStats ? 1u : 0u;  // installed only for WG: counting off (live switch in the menu)
        if (cfg.wg) {
            // rdtsc ticks per microsecond for WG_WindowUs (the window only ever makes the gate more stock-like)
            LARGE_INTEGER q0, q1;
            QueryPerformanceCounter(&q0);
            const uint64_t t0 = __rdtsc();
            Sleep(20);
            QueryPerformanceCounter(&q1);
            const uint64_t t1 = __rdtsc();
            const double us = (double)(q1.QuadPart - q0.QuadPart) * 1e6 / (double)cx.qpcFreq;
            const double perUs = us > 0 ? (double)(t1 - t0) / us : 0.0;
            if (perUs < 100.0 || perUs > 10000.0) { Log("WG: rdtsc calibration looks wrong (%.1f ticks/us) - WG not installed", perUs); }
            else {
                g_wgWindowTsc = (uint64_t)(perUs * cfg.wgWindowUs);
                g_wgMax = cfg.wgMaxPending;
                g_wgEnable = cfg.wg == 1 ? 1u : 0u;  // 2 = installed, switched off (live A/B)
                wg_installed = 1;
            }
        }
        return true;
    });
    if (s_wsDone && !wkDone) Log("WS: the wake-check caller split needs the WK site (40A4C) - not installed, split stays 0");
}

// ---- WG (installed by WS: its caves sit on WS sites)
void LoadWG(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.wg = I(L"Patches", L"WG", c.wg);
}
void LoadWGTuning(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.wgMaxPending = std::clamp(I(L"Tuning", L"WG_MaxPending", c.wgMaxPending), 1, 8);
    c.wgWindowUs = std::clamp(I(L"Tuning", L"WG_WindowUs", c.wgWindowUs), 100, 100000);
    c.wgAuto = std::clamp(I(L"Tuning", L"WG_Auto", c.wgAuto), 0, 1);
}
bool TuneWG(const char* key, const char* val, char* reply, size_t n) {
    if (_stricmp(key, "WG_Auto") != 0) return false;
    if (strcmp(val, "0") != 0 && strcmp(val, "1") != 0) { snprintf(reply, n, "WG_Auto must be 0 or 1 (got %s)", val); return false; }
    if (!s_wgDone) { snprintf(reply, n, "WG_Auto needs [Patches] WG = 1 or 2 at the start of the game"); return false; }
    InterlockedExchange(&waitspin::autoGate, atoi(val));
    snprintf(reply, n, "WG_Auto = %s", val);
    Log("LIVE tuning: %s", reply);
    return true;
}
void InstallWG(const ef::InstallCtx&) {
    const Settings& cfg = set;
    if (cfg.wg && cfg.wgAuto) InterlockedExchange(&waitspin::autoGate, 1);
    if (s_wsDone && wg_installed)
        Log("WG: wake gate on the wake-one sites 48C6B / 48D06 installed (switch %s, MaxPending %ld, window %d us); worker "
            "sleep 1A6BC35 wrapped", g_wgEnable ? "ON" : "off", g_wgMax, cfg.wgWindowUs);
    if (cfg.wg && !s_wsDone) Log("WG: needs the WS sites - not installed");
    s_wgDone = s_wsDone && wg_installed;
}

// ---- ED
void LoadED(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.ed = I(L"Patches", L"ED", c.ed);
}
void InstallED(const ef::InstallCtx& cx) {
    const Settings& cfg = set;
    const auto& expOn = cx.on;
    const auto& findItem = cx.item;
    constexpr auto calleeOf = &ef::Callee;
    s_edDone = expOn("ED", [&]() {
        Item* k = findItem("EDk");
        Item* j = findItem("EDj");
        const uintptr_t kick = calleeOf(k->addr), join = calleeOf(j->addr);
        if (kick != k->expect || join != j->expect) {
            PSkip_Off("EngineFix", "ED", "ED");  // #163749
            return false;
        }
        ed_kickFn = kick;
        ed_joinFn = join;
        ed_enable = cfg.ed == 1 ? 1u : 0u;  // 2 = installed with the switch off (live A/B from the menu)
        return true;
    });
    if (s_edDone) Log("ED: EffectDisp empty-list skip installed, switch %s", ed_enable ? "ON" : "off");
}

// ---- RWb
void LoadRWb(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.rwb = I(L"Patches", L"RWb", c.rwb);
}
void InstallRWb(const ef::InstallCtx& cx) {
    // RWb (notes\stutter.md 3.5): ResStateWaitSwap's cold spin; the wake moves behind the Sleep(0) wrap test (one futile pool-1
    // wake per 256 spins instead of one per spin). Next launch only; no menu item. The cave of loading/loadonly.cpp, always on.
    cx.own("RWb", cx.rwbCave);
}

// ---- KIDS Job Scheduler Batch 1 (installed after WS/WG, J1, LK, WK so deps stay clean)
// ---- WF
void LoadWF(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.wf = I(L"Patches", L"WF", c.wf);
}
void InstallWF(const ef::InstallCtx& cx) {
    const Settings& cfg = set;
    const auto& expGroup = cx.group;
    if (expGroup("WF", cfg.wf != 0, nullptr))
        Log("WF: Wake-Forward installed (JobWakeOneInPool 48B9C + JobWakeOne 48C84 scan 0..N-1; Worker 0 first)");
}

// ---- J2
void LoadJ2(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.j2 = I(L"Patches", L"J2", c.j2);
}
void InstallJ2(const ef::InstallCtx& cx) {
    const Settings& cfg = set;
    const auto& expGroup = cx.group;
    const auto& findItem = cx.item;
    if (expGroup("J2", cfg.j2 != 0, [&]() {
        uint8_t* p1 = findItem("J2p1")->addr;
        uint8_t* p2 = findItem("J2p2")->addr;
        uint8_t* p3 = findItem("J2p3")->addr;
        uint8_t* p4 = findItem("J2p4")->addr;
        uint8_t* p5 = findItem("J2p5")->addr;
        j2_res_40E64  = (uint64_t)(uintptr_t)(p1 + 8);
        j2_skip_40E83 = (uint64_t)(uintptr_t)(p1 + (0x40E83 - 0x40E5C));
        j2_res_3FFFE  = (uint64_t)(uintptr_t)(p2 + 8);
        j2_skip_40012 = (uint64_t)(uintptr_t)(p2 + (0x40012 - 0x3FFF6));
        j2_res_3F075  = (uint64_t)(uintptr_t)(p3 + 8);
        j2_skip_3F089 = (uint64_t)(uintptr_t)(p3 + (0x3F089 - 0x3F06D));
        j2_res_41659  = (uint64_t)(uintptr_t)(p4 + 5);
        j2_res_41699  = (uint64_t)(uintptr_t)(p5 + 5);
        return true;
    }))
        Log("J2: savedPriority double-xchg plain-load guard (5 sites) + 10 extended plain-load atomics installed");
}

// ---- NS
void LoadNS(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.ns = I(L"Patches", L"NS", c.ns);
}
void LoadNSTuning(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.nsPauses = std::clamp(I(L"Tuning", L"NS_Pauses", c.nsPauses), 0, 256);
    c.nsYieldEvery = std::clamp(I(L"Tuning", L"NS_YieldEvery", c.nsYieldEvery), 0, 4096);
}
void InstallNS(const ef::InstallCtx& cx) {
    const Settings& cfg = set;
    const auto& expGroup = cx.group;
    const auto& findItem = cx.item;
    const auto InModule = cx.inModule;
    if (expGroup("NS", cfg.ns != 0, [&]() {
        uint8_t* b = findItem("NSb")->addr;  // 33 C9 FF 15 disp32
        if (b[2] != 0xFF || b[3] != 0x15) { PSkip_Off("EngineFix", "NS", "NS"); return false; }
        const uintptr_t iat = (uintptr_t)(b + 8 + *(const int32_t*)(b + 4));
        if (!InModule(iat)) { PSkip_Off("EngineFix", "NS", "NS"); return false; }
        ns_iatSleep = (uint64_t)iat;
        HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
        ns_pSwitchToThread = (uint64_t)(uintptr_t)(k32 ? GetProcAddress(k32, "SwitchToThread") : nullptr);
        ns_pauses = (uint32_t)cfg.nsPauses;
        ns_yieldEvery = (uint32_t)cfg.nsYieldEvery;
        return true;
    }))
        Log("NS: JobHelpStep NoSleepFlag PAUSE/yield backoff installed (NS_Pauses=%u, NS_YieldEvery=%u)", ns_pauses, ns_yieldEvery);
}
bool TuneNS(const char* key, const char* val, char* reply, size_t n) {
    if (!_stricmp(key, "NS_Pauses")) {
        const int v = std::clamp(atoi(val), 0, 256);
        InterlockedExchange(reinterpret_cast<volatile LONG*>(&ns_pauses), (LONG)v);
        snprintf(reply, n, "NS_Pauses = %d", v);
        Log("LIVE tuning: %s", reply);
        return true;
    }
    if (!_stricmp(key, "NS_YieldEvery")) {
        const int v = std::clamp(atoi(val), 0, 4096);
        InterlockedExchange(reinterpret_cast<volatile LONG*>(&ns_yieldEvery), (LONG)v);
        snprintf(reply, n, "NS_YieldEvery = %d", v);
        Log("LIVE tuning: %s", reply);
        return true;
    }
    return false;
}

// ---- PFG
void LoadPFG(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.pfg = I(L"Patches", L"PFG", c.pfg);
}
void InstallPFG(const ef::InstallCtx& cx) {
    const Settings& cfg = set;
    const auto& expGroup = cx.group;
    if (expGroup("PFG", cfg.pfg != 0, nullptr))
        Log("PFG: ObjUpdateJobRoot JobParallelForSplit grainSize 1 -> 16 installed (18296B)");
}

const ef::SwitchRow kRowWS = {"WakeStats", &set.wakeStats, &s_wsDone, &ws_enable};
const ef::SwitchRow kRowWG = {"WG", &set.wg, &s_wgDone, &g_wgEnable};
const ef::SwitchRow kRowED = {"ED", &set.ed, &s_edDone, &ed_enable};

}  // namespace

bool WkInstalled() { return wkDone; }
volatile long long* WgSkipped() { return &g_wgSkipped; }

void LogWakeStats(int sec) {
    if (s_wsDone && ws_enable && sec % 30 == 0) WakeStatsLog();
}

void LogWg(int sec) {
    if (wg_installed && sec % 30 == 0) {
        static LONG64 pS = 0, pC = 0, pT = 0;
        const LONG64 s = g_wgSkipped, c = g_wgCounted, t = g_wgStale;
        long pend = 0, peak = 0;
        for (const WgPoolState& ps : g_wgPool) {
            pend += ps.pending > 0 ? ps.pending : 0;
            peak = std::max(peak, (long)ps.pending);
        }
        Log("stats/s WG: wake-one wakes skipped %lld, counted (worker on its way) %lld, stale window -> woke %lld | "
            "pending now %ld (max per pool %ld), switch %s",
            (s - pS) / 30, (c - pC) / 30, (t - pT) / 30, pend, peak, g_wgEnable ? "ON" : "off");
        pS = s; pC = c; pT = t;
    }
}

void StartWkRate() {
    s_pKs = wk_skipped;
    s_pKk = wk_kept;
}

const ef::Feature kWK = {"WK", &LoadWK, &InstallWK, nullptr, &RateWK};
const ef::Feature kWS = {"WS", &LoadWS, &InstallWS, nullptr, nullptr, nullptr, &kRowWS, 1};
const ef::Feature kWG = {"WG", &LoadWG, &InstallWG, nullptr, nullptr, &TuneWG, &kRowWG, 1};
const ef::Feature kWGTuning = {"WG", &LoadWGTuning};
const ef::Feature kED = {"ED", &LoadED, &InstallED, nullptr, nullptr, nullptr, &kRowED, 1};
const ef::Feature kRWb = {"RWb", &LoadRWb, &InstallRWb};
const ef::Feature kWF = {"WF", &LoadWF, &InstallWF};
const ef::Feature kJ2 = {"J2", &LoadJ2, &InstallJ2};
const ef::Feature kNS = {"NS", &LoadNS, &InstallNS, nullptr, nullptr, &TuneNS};
const ef::Feature kNSTuning = {"NS", &LoadNSTuning};
const ef::Feature kPFG = {"PFG", &LoadPFG, &InstallPFG};

}  // namespace jobwakes
