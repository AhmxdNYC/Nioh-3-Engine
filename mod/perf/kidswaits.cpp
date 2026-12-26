// kidswaits.cpp - see ../shared/ef/kidswaits.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <intrin.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../shared/ef/kidswaits.h"
#include "../Nioh3EngineFix/src/patcher.h"
#include "../shared/gamerva.h"
#include "../shared/pattern_skip.h"
#include "drainwait.h"
#include "gpuclass.h"
#include "meshletwait.h"

namespace kidswaits {
bool g_rdInstallUncertain = false;
bool g_mwInstallUncertain = false;
bool g_awInstallUncertain = false;
bool g_axInstallUncertain = false;
bool g_pdInstallUncertain = false;
}  // namespace kidswaits

// ---- wait state, and the functions the caves call (caves.asm: by name) ----------------------------------------------
namespace {
drainwait::State g_rd;
extern "C" uint64_t rd_resume;
extern "C" bool RDWait(uint8_t* ring) { return g_rd.Poll(ring); }
extern "C" void RDComplete(uint8_t* ring) { g_rd.Complete(ring); }
meshletwait::State g_mw;
extern "C" void MWWait(uint8_t* m) { g_mw.Round(m + 0x5F8); }
extern "C" void MWComplete(uint8_t* m) { g_mw.Complete(m + 0x5F8); }
meshletwait::TaskState g_aw;  // #751 KIDS worker-task waits (AsyncSlotJoin 3EB38, WaitReqMap 4A4F1C)
extern "C" uint64_t aw_setbits;
extern "C" void AWWait(volatile LONG* task) { g_aw.Round(task); }
extern "C" void AWComplete(volatile LONG* task) { g_aw.Complete(task); }
// AX (#185491 items 3+4): SubReqLoad join in MeshletRequestJob (SRJ) + MW cold task path (MWC), readers on AW's writer.
volatile LONG g_srjWaits = 0, g_srjIdle = 0;
extern "C" void SRJWait(uint8_t* m, uint32_t n) {
    if (volatile LONG* p = meshletwait::FirstBusyTask(m, n)) { InterlockedIncrement(&g_srjWaits); g_aw.Round(p); }
    else InterlockedIncrement(&g_srjIdle);  // none busy: the native round re-checks and exits
}
// PD (#185491 item 2): present-queue drain spin 252730 -> PAUSE backoff + SwitchToThread, native re-check decides.
meshletwait::PresentDrain g_pd;
extern "C" uint64_t pd_resume;
extern "C" void PdsBackoff(const volatile uint8_t* q) { g_pd.Backoff(q); }
#include "framewaitpark.h"
extern "C" uint64_t fwp_resume;
}  // namespace

namespace kidswaits {

Settings set;

namespace {

auto& Log = N3EngineFix_Log;
using patcher::Item;

// ---- RD
void LoadRD(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.rd = std::clamp(I(L"Patches", L"RD", -1), -1, 1);  // startup-only paired renderer drain (-1 = auto on <= FewCores_MaxCpus physical cores)
}
void InstallRD(const ef::InstallCtx& cx) {
    const Settings& cfg = set;
    const auto& expGroup = cx.group;
    const auto GameAddr = cx.gameAddr;
    if (cfg.rd) {
        HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
        auto wait = kb ? reinterpret_cast<meshletwait::WaitFn>(GetProcAddress(kb, "WaitOnAddress")) : nullptr;
        auto wake = kb ? reinterpret_cast<meshletwait::WakeFn>(GetProcAddress(kb, "WakeByAddressAll")) : nullptr;
        const bool installed = expGroup("RD", wait && wake, [&]() {
            if (!GameAddr(0x1A7C3F5, rd_resume, "RD", nullptr)) return false;
            g_rd.wait=wait; g_rd.wake=wake; g_rd.enabled=true;
            return true;
        });
        if (!installed && !g_rdInstallUncertain) g_rd.enabled=false;
        Log("RD: %s (paired renderer drain; startup-only; full native predicate retained)",
            installed ? "ON" : g_rdInstallUncertain ? "UNRESOLVED publication; helpers retained" : "stock retained");
    }
}

// ---- MW
void LoadMW(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.mw = I(L"Patches", L"MW", 1);  // default on (#185146); 0 = stock, never Auto
    c.waitSpinUs = std::clamp(I(L"Tuning", L"WaitSpinUs", 0), 0, 200);
}
// WaitSpinUs (waitspin.h). The rounds below start sleeping at once; the check is added when the key asks for it.
double g_tscPerUs = 0;
void SpinSet(int us) {
    if (us > 0 && !g_tscPerUs) g_tscPerUs = waitspin::TscPerUs();
    InterlockedExchange64(&waitspin::budget, (LONG64)(us * g_tscPerUs));
}
// stats thread: may this PC spin at all? Asked once, and only when a check is switched on (the graphics card is not asked for nothing).
int OwnCpus(int def) {  // the processors this process may use now
    DWORD_PTR mine = 0, all = 0;
    return GetProcessAffinityMask(GetCurrentProcess(), &mine, &all) && mine ? (int)__popcnt64(mine) : def;
}
void TickSpin(unsigned) {
    if (waitspin::decided) { waitspin::gate.own = OwnCpus(waitspin::pc.logical); return; }
    if (!waitspin::budget && !waitspin::autoGate) return;
    const bool integrated = gpuclass::OfDefault(Log) == gpuclass::kIntegrated;
    const char* no = waitspin::WhyNot(waitspin::pc, integrated);
    waitspin::gate.cpus = waitspin::pc.logical;
    waitspin::gate.own = waitspin::pc.own;
    if (!no) InterlockedExchange(&waitspin::gate.allowed, 1);
    InterlockedExchange(&waitspin::decided, 1);
    Log("waits: a short check before sleeping %s%s (%d cores, %d of %d logical processors)", no ? "stays off here: " : "while a processor is free",
        no ? no : "", waitspin::pc.phys, waitspin::pc.own, waitspin::pc.logical);
}
bool TuneSpin(const char* key, const char* val, char* reply, size_t n) {
    if (_stricmp(key, "WaitSpinUs") != 0) return false;
    char* end = nullptr;
    const long us = strtol(val, &end, 10);
    if (end == val || *end || us < 0 || us > 200) { snprintf(reply, n, "WaitSpinUs must be 0 to 200 (got %s)", val); return false; }
    if (!g_mw.enabled && !g_aw.enabled) { snprintf(reply, n, "WaitSpinUs needs [Patches] MW or AW, neither is installed"); return false; }
    SpinSet((int)us);
    snprintf(reply, n, "WaitSpinUs = %ld", us);
    Log("LIVE tuning: %s", reply);
    return true;
}
void InstallMW(const ef::InstallCtx& cx) {
    const Settings& cfg = set;
    waitspin::pc.phys = cx.physCores; waitspin::pc.few = cx.fewCoresMax; waitspin::pc.wine = cx.wine;
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    waitspin::pc.logical = (int)si.dwNumberOfProcessors;
    waitspin::pc.own = OwnCpus(waitspin::pc.logical);
    if (cfg.waitSpinUs) SpinSet(cfg.waitSpinUs);
    const auto& expGroup = cx.group;
    // MW reader + completion writer are ONE atomic group: never timeout-only install.
    if (cfg.mw) {
        HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
        auto wait = kb ? reinterpret_cast<meshletwait::WaitFn>(GetProcAddress(kb, "WaitOnAddress")) : nullptr;
        auto wake = kb ? reinterpret_cast<meshletwait::WakeFn>(GetProcAddress(kb, "WakeByAddressAll")) : nullptr;
        const bool installed = expGroup("MW", wait && wake, [&]() {
            g_mw.wait = wait; g_mw.wake = wake; g_mw.enabled = true;
            return true;
        });
        if (!installed && !g_mwInstallUncertain) g_mw.enabled = false;
        Log("MW: %s (paired meshlet completion wait/wake; startup-only; no job work skipped)",
            installed ? "ON" : g_mwInstallUncertain ? "UNRESOLVED publication; keep paired helpers valid" : "skipped, stock retained");
    }
}

// ---- AW
void LoadAW(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.aw = std::clamp(I(L"Patches", L"AW", 1), 0, 2);  // #751 default on (#185444); 0 = stock, never Auto
}
bool awOn = false;
void InstallAW(const ef::InstallCtx& cx) {
    const Settings& cfg = set;
    const auto& expGroup = cx.group;
    const auto& findItem = cx.item;
    constexpr auto calleeOf = &ef::Callee;
    uint8_t* const g_base = cx.base;
    // AW (#751): both KIDS task readers + the worker completion writer are ONE atomic group (a reader without the
    // writer would sleep out the 1 ms timeout every round). AW=2 adds AWK (kick once per 256-poll round instead of a
    // SetEvent on every poll), only on top of an installed AW.
    if (cfg.aw) {
        HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
        auto wait = kb ? reinterpret_cast<meshletwait::WaitFn>(GetProcAddress(kb, "WaitOnAddress")) : nullptr;
        auto wake = kb ? reinterpret_cast<meshletwait::WakeFn>(GetProcAddress(kb, "WakeByAddressAll")) : nullptr;
        const bool installed = expGroup("AW", wait && wake, [&]() {
            Item* w = findItem("AWW");
            if (!w || !w->addr) return false;
            const uintptr_t setbits = calleeOf(w->addr);
            if (setbits != (uintptr_t)(g_base + Grva(0x42050))) { Log("AW: completion callee differs from 42050 - stock retained"); return false; }
            aw_setbits = (uint64_t)setbits;
            g_aw.wait = wait; g_aw.wake = wake; g_aw.enabled = true;
            return true;
        });
        if (!installed && !g_awInstallUncertain) g_aw.enabled = false;
        awOn = installed;
        Log("AW: %s (paired KIDS task wait/wake: LLCulling join 3EB38 + ReqMap 4A4F1C; startup-only; no work skipped)",
            installed ? "ON" : g_awInstallUncertain ? "UNRESOLVED publication; keep paired helpers valid" : "skipped, stock retained");
        if (cfg.aw == 2) {
            const bool kick = installed && expGroup("AWK", true, nullptr);
            Log("AWK: %s (task kick once per 256-poll round instead of every poll)", kick ? "ON" : "skipped, stock kicks retained");
        }
    }
}

// ---- AX
void LoadAX(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.ax = std::clamp(I(L"Patches", L"AX", 1), 0, 1);  // #185491; default 1, gated by FewCoresOnly (#185936)
}
void InstallAX(const ef::InstallCtx& cx) {
    const Settings& cfg = set;
    const auto& expGroup = cx.group;
    // AX (#185491 items 3+4): two more readers of AW's KIDS task wait (SubReqLoad join 4A2D0 cold 19285F8, MW cold task
    // path 1927A17). They rely on AW's writer (AWW wakes every task completion), so they install only on top of an
    // installed AW; one strict atomic group like AW.
    if (cfg.ax) {
        if (!awOn) Log("AX: skipped (needs AW = 1 or 2 installed), stock retained");
        else {
            const bool installed = expGroup("AX", true, nullptr);
            Log("AX: %s (AW extras: SubReqLoad join 4A2D0 + MW task path 3FD10 wait on the KIDS task; startup-only; no work skipped)",
                installed ? "ON" : g_axInstallUncertain ? "UNRESOLVED publication; keep paired helpers valid" : "skipped, stock retained");
        }
    }
}

// ---- PD
void LoadPD(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.pd = std::clamp(I(L"Patches", L"PD", 1), 0, 1);  // #185491; default 1, gated by FewCoresOnly (#185936)
}
void InstallPD(const ef::InstallCtx& cx) {
    const Settings& cfg = set;
    const auto& expGroup = cx.group;
    const auto& findItem = cx.item;
    // PD (#185491 item 2): present-queue drain leaf 252730 spins on push != pop with no pause. Backoff only (PAUSE x64,
    // then SwitchToThread); the native re-check at 252732 still decides. Strict group: the Game thread may be spinning
    // inside the 5-byte site at install, so the frozen RIP check rejects 252747..25274A.
    if (cfg.pd) {
        HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
        auto yield = k32 ? reinterpret_cast<meshletwait::PresentDrain::YieldFn>(GetProcAddress(k32, "SwitchToThread")) : nullptr;
        const bool installed = expGroup("PD", yield != nullptr, [&]() {
            Item* it = findItem("PDS");
            if (!it || !it->addr) return false;
            const uint8_t* head = it->addr - 0x14;  // 252732: mov eax,[rcx+30h]; cmp [rcx+2Ch],eax (deps checked)
            static const uint8_t kHead[] = {0x8B, 0x41, 0x30, 0x39, 0x41, 0x2C};
            if (memcmp(head, kHead, sizeof(kHead))) {
                Log("PD: loop head differs from 252732 - stock retained");
                PSkip_Off("EngineFix", "PD present drain", "PDS");
                return false;
            }
            pd_resume = (uint64_t)(uintptr_t)head;
            g_pd.yield = yield; g_pd.enabled = true;
            return true;
        });
        if (!installed && !g_pdInstallUncertain) g_pd.enabled = false;
        Log("PD: %s (present-queue drain spin 252730: PAUSE x64 then SwitchToThread; native re-check decides; startup-only)",
            installed ? "ON" : g_pdInstallUncertain ? "UNRESOLVED publication; keep helpers valid" : "skipped, stock retained");
    }
}

// ---- FWP
void LoadFWP(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.fwp = I(L"Patches", L"FWP", 0);  // explicit opt-in, never Auto
    c.fwpSpinUs = std::clamp(I(L"Patches", L"FWP_SpinUs", 200), 0, 2000);
    c.fwpSleepUs = std::clamp(I(L"Patches", L"FWP_SleepUs", 100), 20, 1000);
}
void InstallFWP(const ef::InstallCtx& cx) {
    const Settings& cfg = set;
    const auto& expGroup = cx.group;
    const auto& findItem = cx.item;
    uint8_t* const g_base = cx.base;
    // FWP (#101247): RenderWaitForFrame job spin 4A4F1C -> kick once + own high-res timer park. Single site, main thread.
    if (cfg.fwp == 1 || cfg.fwp == 2) {
        g_fwpMode = cfg.fwp; g_fwpSpinUs = cfg.fwpSpinUs; g_fwpSleepUs = cfg.fwpSleepUs;
        g_fwpOn = expGroup("FWP", true, [&]() {
            Item* it = findItem("FWP");
            if (!it || !it->addr) return false;
            if (memcmp(it->addr, it->seen.data(), it->seen.size()) != 0) {
                Log("FWP: AW = 2 (AWK) already changed the same place - FWP refused; use AW = 1 to run FWP");
                return false;
            }
            const uint8_t* a = it->addr;  // 48 8B 8F C8 01 00 00 | E8 rel32 (kick) | FF C3 84 DB | 0F 85 rel32 (loop head)
            if (a[7] != 0xE8 || a[16] != 0x0F || a[17] != 0x85) { PSkip_Off("EngineFix", "FWP", "FWP"); return false; }  // #163749
            const uintptr_t kick = (uintptr_t)(a + 12) + *reinterpret_cast<const int32_t*>(a + 8);
            const uintptr_t head = (uintptr_t)(a + 22) + *reinterpret_cast<const int32_t*>(a + 18);
            if (kick != (uintptr_t)(g_base + Grva(0x3EB04)) || head != (uintptr_t)(g_base + Grva(0x4A4F3B))) {
                Log("FWP: kick/loop-head targets differ from 3EB04/4A4F3B - stock retained");
                PSkip_Off("EngineFix", "FWP", "FWP");  // #163749
                return false;
            }
            LARGE_INTEGER q; QueryPerformanceFrequency(&q); g_fwpQpf = q.QuadPart;
            if (g_fwpMode == 1) {
                g_fwpTimer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
                if (!g_fwpTimer) { Log("FWP: no high-resolution timer - stock retained"); return false; }
            }
            g_fwpKick = reinterpret_cast<void (*)(void*)>(kick);
            fwp_resume = (uint64_t)head;
            return true;
        });
        Log("FWP: %s (RenderWaitForFrame job spin 4A4F1C; mode %d = %s, spin %d us, sleep step %d us)",
            g_fwpOn ? "installed" : "NOT installed", g_fwpMode, g_fwpMode == 1 ? "kick once + timer park" : "measure-only stock loop",
            g_fwpSpinUs, g_fwpSleepUs);
    }
}

}  // namespace

void LogFwp(int sec, int64_t qpcFreq) {
    if (g_fwpOn && sec % 30 == 0) {
        static LONG pC = 0, pP = 0, pK = 0, pB = 0;
        static LONG64 pT = 0;
        const LONG c = g_fwpCalls, pk = g_fwpParks, kc = g_fwpKicks, b = g_fwpBounded;
        const LONG64 t = g_fwpTicks, mx = InterlockedExchange64(&g_fwpMaxTicks, 0);
        const double ms = (double)(t - pT) * 1e3 / (double)qpcFreq;
        Log("stats/s FWP: frame-wait spins %ld/30s, total %.1f ms/30s (avg %.0f us, max %.0f us), timer parks %ld, kicks %ld, "
            "bounded %ld (mode %d)", c - pC, ms, c > pC ? ms * 1e3 / (double)(c - pC) : 0.0,
            (double)mx * 1e6 / (double)qpcFreq, pk - pP, kc - pK, b - pB, g_fwpMode);
        pC = c; pP = pk; pK = kc; pB = b; pT = t;
    }
}

void LogTotals() {
    if (g_rd.enabled) Log("RD totals: rounds %ld timeouts %ld wakes %ld errors %ld fallback %ld",
        g_rd.rounds,g_rd.timeouts,g_rd.wakes,g_rd.errors,g_rd.failed);
    if (g_mw.enabled) Log("MW totals: wait rounds %ld timeouts %ld wakes %ld errors %ld",
        g_mw.rounds, g_mw.timeouts, g_mw.wakes, g_mw.errors);
    if (g_aw.enabled) Log("AW totals: wait rounds %ld timeouts %ld wakes %ld errors %ld",
        g_aw.rounds, g_aw.timeouts, g_aw.wakes, g_aw.errors);
    if (waitspin::budget) Log("waits: short checks MW %lld, %lld ended the wait | AW %lld, %lld | free processors %.1f (%s)",
        waitspin::spinMw.tries, waitspin::spinMw.hits, waitspin::spinAw.tries, waitspin::spinAw.hits, waitspin::gate.load.freeCpus,
        waitspin::gate.free ? "check first" : "sleep at once");
    if (g_srjWaits || g_srjIdle) Log("AX totals: SRJ waits %ld none-busy %ld", g_srjWaits, g_srjIdle);
    if (g_pd.enabled) Log("PD totals: backoff rounds %ld done-in-spin %ld yields %ld",
        g_pd.rounds, g_pd.quick, g_pd.yields);
}

const ef::Feature kRD = {"RD", &LoadRD, &InstallRD};
const ef::Feature kMW = {"MW", &LoadMW, &InstallMW, &TickSpin, nullptr, &TuneSpin};
const ef::Feature kAW = {"AW", &LoadAW, &InstallAW};
const ef::Feature kAX = {"AX", &LoadAX, &InstallAX};
const ef::Feature kPD = {"PD", &LoadPD, &InstallPD};
const ef::Feature kFWP = {"FWP", &LoadFWP, &InstallFWP};

}  // namespace kidswaits
