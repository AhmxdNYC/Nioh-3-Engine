// hitchlog.cpp - [Debug] HitchLog: one line per game-thread frame gap over HitchLogMs. See hitchlog.h.
// Line (grep HITCH; parsed by tools\hitch_from_log.py, keep the field names stable):
//   HITCH #3 gap 812.4 ms | gt cpu 9.8 ms 1% | proc cpu 140.2 ms 0.17 cores | pf 1234 | rd 12.3 MB 45 ops | wr 0.1 MB |
//   last GF 790.1 ms end 0.4 ms ago | max GF 790.1 ms tid 1234 game | waits W3 0 L1 1 F1 0 W6 1/2.1 GF 3/790.5 DS 0/0.0 |
//   bks ecl 0.0 idle 0.3 recyc 0.0 tok95 1.2 | frame drain 0.4/0.2 full 0.0 hw 0.0 sync 0.0/0.0 | pj pso 3 miss 0 |
//   menu 0 pause 0 mode 0 act 0 | ld A 3/10 B -/- infl 1 | ram 3300/31890 MB load 89% | commit 41000/46000 MB |
//   ws 9100 MB | vram 7012/7600 MB | t 412.3 s
#include <windows.h>
#include <psapi.h>
#include <d3d12.h>
#include <dxgi1_4.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <intrin.h>

#include "bkstats.h"
#include "clockhealth_core.h"
#include "hitchlog.h"
#include "hitchwho.h"
#include "dg_feed.h"
#include "memstats.h"
#include "perfsnap.h"
#include "perfsnap_core.h"
#include "vfxstats.h"
#include "../shared/session_ctx.h"  // session.mode / training.active / training.beat (2.0.28 layers audit)

namespace hitchlog {

volatile long g_on = 0;

namespace {

void (*g_log)(const char*, ...) = nullptr;
int64_t g_freq = 1;
int64_t g_threshTicks = 0;
int64_t g_t0 = 0;
SRWLOCK g_lock = SRWLOCK_INIT;
const char* const kStageName[kNumStages] = {"-", "W3", "L1", "F1", "W6", "GF", "DS"};

N3PbCounters g_c{};  // the hook side's wait counters (Probe tool feed; all null while nobody feeds)
// longest single wait since the last game present: (ticks << 4) | stage, plus the thread that waited
volatile long long g_maxPack = 0;
volatile DWORD g_maxTid = 0;
// last wait on the game's presenting thread
volatile DWORD g_gameTid = 0;
volatile long g_lastStage = 0;
volatile long long g_lastTicks = 0, g_lastEnd = 0;

struct Prev {
    bool valid = false;
    DWORD tid = 0;
    int64_t qpc = 0;
    uint64_t thrCpu = 0, procCpu = 0;  // 100 ns
    DWORD faults = 0;
    uint64_t rdBytes = 0, rdOps = 0, wrBytes = 0;
    long w[kNumStages] = {};          // existing counters W3 L1 F1 W6 GF DS (index = Stage)
    long long wt[kNumStages] = {};    // their QPC tick totals where the mod keeps one (W6 GF DS)
    bool bk = false;                  // engine back-end cumulative waits read
    uint64_t vfxEmitCalls = 0;        // PAM1 cumulative CPU emitter calls at previous present
    double bkMs[4] = {};              // bkstats::CumWaitsMs
    uint64_t pjSeen = 0, pjMiss = 0;  // PJ: engine PSO creates seen / handover misses
    int pjMode = 0;
};
long Rd(volatile long* p) { return p ? *p : 0; }
long long Rd(volatile long long* p) { return p ? *p : 0; }
Prev g_prev;
long g_hitches = 0;

IDXGIAdapter3* volatile g_adapter = nullptr;

uint64_t Ft(const FILETIME& f) { return (uint64_t)f.dwHighDateTime << 32 | f.dwLowDateTime; }

using CreateFactory1Fn = HRESULT(WINAPI*)(REFIID, void**);

// the system dxgi.dll (skips OptiScaler / Streamline proxies), hardware adapter with the most dedicated VRAM
DWORD WINAPI AdapterThread(void*) {
    Sleep(20000);  // well after the game made its device; never from the Present hook
    wchar_t path[MAX_PATH];
    const UINT n = GetSystemDirectoryW(path, MAX_PATH);
    if (!n || n + 10 >= MAX_PATH) return 0;
    wcscat_s(path, L"\\dxgi.dll");
    HMODULE m = GetModuleHandleW(path);
    if (!m) m = LoadLibraryW(path);
    auto create = m ? reinterpret_cast<CreateFactory1Fn>(GetProcAddress(m, "CreateDXGIFactory1")) : nullptr;
    IDXGIFactory1* f = nullptr;
    if (!create || FAILED(create(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&f))) || !f) {
        if (g_log) g_log("HitchLog: no DXGI factory - VRAM not in the hitch lines");
        return 0;
    }
    IDXGIAdapter1* best = nullptr;
    SIZE_T bestMem = 0;
    IDXGIAdapter1* a = nullptr;
    for (UINT i = 0; f->EnumAdapters1(i, &a) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 d{};
        if (SUCCEEDED(a->GetDesc1(&d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && (!best || d.DedicatedVideoMemory > bestMem)) {
            if (best) best->Release();
            best = a;
            bestMem = d.DedicatedVideoMemory;
        } else {
            a->Release();
        }
    }
    f->Release();
    IDXGIAdapter3* a3 = nullptr;
    if (best && SUCCEEDED(best->QueryInterface(__uuidof(IDXGIAdapter3), reinterpret_cast<void**>(&a3))) && a3) g_adapter = a3;
    if (best) best->Release();
    if (g_log) g_log("HitchLog: VRAM source %s (%.0f MB dedicated)", g_adapter ? "found" : "not found", (double)bestMem / 1048576.0);
    return 0;
}

bool Vram(double* used, double* budget) {
    double nlU = 0, nlB = 0;
    if (memstats::Vram(used, budget, &nlU, &nlB)) return true;
    IDXGIAdapter3* a = g_adapter;
    if (!a) return false;
    DXGI_QUERY_VIDEO_MEMORY_INFO i{};
    if (FAILED(a->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &i))) return false;
    *used = (double)i.CurrentUsage / 1048576.0;
    *budget = (double)i.Budget / 1048576.0;
    return true;
}

// Training's session.mode (1 Boss Match, 2 Practice) and training.active (bit 2 = summoned bosses alive) ctx keys, -1 each when
// Training publishes nothing (shared/session_ctx.h; 2.0.28 layers audit: no Training export). As menu.cpp TrainingMode.
void TrainingState(int* mode, int* active) {
    const Nioh3CoreApi* c = dg::Core();
    if (!c) { *mode = -1; *active = -1; return; }
    N3SessRead(c->ctx_get(N3CTX_TR_BEAT, 0), c->ctx_get(N3CTX_SESSION_MODE, 0), c->ctx_get(N3CTX_TR_ACTIVE, 0), GetTickCount64(), mode, active);
}

// ---- CLOCK log (#166315): startup clock facts + one 'CLOCK 30s' line (clockhealth_core.h) ----
clockhealth::Acc g_clk;
int64_t g_clkNext = 0;       // QPC of the next CLOCK 30s line; 0 = window not begun
int64_t g_bossNext = 0;      // QPC of the next Training boss-state read (1 per second)
bool g_boss = false;
long g_clkLines = 0;

uint64_t InterruptNow() {
    ULONGLONG t = 0;
    QueryUnbiasedInterruptTime(&t);
    return t;
}

using NtQueryTimerResolutionFn = LONG(NTAPI*)(PULONG, PULONG, PULONG);
// current / finest / coarsest Windows timer resolution in ms (-1 when unknown)
void TimerRes(double* cur, double* finest, double* coarsest) {
    *cur = *finest = *coarsest = -1;
    static NtQueryTimerResolutionFn q = nullptr;
    if (!q)
        if (HMODULE nt = GetModuleHandleW(L"ntdll.dll")) q = reinterpret_cast<NtQueryTimerResolutionFn>(GetProcAddress(nt, "NtQueryTimerResolution"));
    ULONG c = 0, f = 0, k = 0;  // 100 ns; NT names: coarsest, finest, current
    if (q && q(&c, &f, &k) == 0) {
        *coarsest = c / 1e4;
        *finest = f / 1e4;
        *cur = k / 1e4;
    }
}

DWORD RegDword(const wchar_t* key, const wchar_t* val, DWORD def) {
    DWORD v = 0, n = sizeof v;
    return RegGetValueW(HKEY_LOCAL_MACHINE, key, val, RRF_RT_REG_DWORD, nullptr, &v, &n) == ERROR_SUCCESS ? v : def;
}

const char* PowerPlan(char* buf, unsigned n) {
    wchar_t g[64] = {};
    DWORD sz = sizeof g;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Power\\User\\PowerSchemes", L"ActivePowerScheme",
                     RRF_RT_REG_SZ, nullptr, g, &sz) != ERROR_SUCCESS)
        return "unknown";
    struct { const wchar_t* id; const char* name; } kn[] = {{L"381b4222", "Balanced"}, {L"8c5e7fda", "High performance"},
                                                         {L"a1841308", "Power saver"}, {L"e9a42b02", "Ultimate"}};
    for (auto& k : kn)
        if (_wcsnicmp(g, k.id, 8) == 0) return k.name;
    std::snprintf(buf, n, "%ls", g);
    return buf;
}

void ClockStartLine() {
    if (!g_log) return;
    int r[4] = {};
    char brand[49] = {};
    __cpuid(r, 0x80000000);
    const unsigned maxExt = (unsigned)r[0];
    bool invTsc = false;
    if (maxExt >= 0x80000004) {
        for (int i = 0; i < 3; ++i) {
            __cpuid(r, 0x80000002 + i);
            memcpy(brand + 16 * i, r, 16);
        }
    }
    if (maxExt >= 0x80000007) {
        __cpuid(r, 0x80000007);
        invTsc = (r[3] >> 8) & 1;
    }
    const char* b = brand;
    while (*b == ' ') ++b;
    for (size_t e = strlen(brand); e && brand[e - 1] == ' '; --e) brand[e - 1] = 0;  // cpuid pads the name with spaces
    RTL_OSVERSIONINFOW os{};
    os.dwOSVersionInfoSize = sizeof os;
    using RtlGetVersionFn = LONG(WINAPI*)(RTL_OSVERSIONINFOW*);
    if (HMODULE nt = GetModuleHandleW(L"ntdll.dll"))
        if (auto f = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(nt, "RtlGetVersion"))) f(&os);
    const bool wine = GetModuleHandleW(L"ntdll.dll") && GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version");
    const DWORD hags = RegDword(L"SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers", L"HwSchMode", 0);
    double tc, tf, tk;
    TimerRes(&tc, &tf, &tk);
    char pb[80];
    const char* plan = PowerPlan(pb, sizeof pb);
    SYSTEM_INFO si{};
    GetNativeSystemInfo(&si);
    g_log("CLOCK start: qpc %lld Hz | invariant TSC %s | timer %.3f ms (finest %.3f, coarsest %.3f) | cpu %s, %lu threads | "
          "os %lu.%lu.%lu%s | HAGS %s | power %s",
          (long long)g_freq, maxExt >= 0x80000007 ? (invTsc ? "yes" : "NO") : "unknown", tc, tf, tk, *b ? b : "unknown",
          (unsigned long)si.dwNumberOfProcessors, (unsigned long)os.dwMajorVersion, (unsigned long)os.dwMinorVersion,
          (unsigned long)os.dwBuildNumber, wine ? " (Wine/Proton)" : "", hags == 2 ? "on" : hags == 1 ? "off" : "default (HwSchMode unset)", plan);
}

// game presenting thread, every frame (under g_lock); dt = QPC since the previous present of the same thread
void ClockFrame(int64_t now, int64_t dt) {
    if (!g_clkNext) {
        g_clk.Begin(now, InterruptNow());
        g_clkNext = now + 30 * g_freq;
        return;
    }
    if (now >= g_bossNext) {  // Training exports, once per second
        int mode = 0, active = 0;
        TrainingState(&mode, &active);
        g_boss = mode > 0 && active > 0 && (active & 2);  // Boss Match or Practice, summoned boss alive (as menu.cpp)
        g_bossNext = now + g_freq;
    }
    g_clk.Add(dt, g_freq, g_boss);
    if (now < g_clkNext) return;
    g_clk.End(now, InterruptNow());
    const clockhealth::Window& w = g_clk.Get();
    const clockhealth::Summary s = clockhealth::Summarize(w, g_freq);
    char flags[96];
    clockhealth::Flags(w, s, flags, sizeof flags);
    double tc, tf, tk;
    TimerRes(&tc, &tf, &tk);
    ++g_clkLines;
    if (g_log)
        g_log("CLOCK 30s #%ld: %s | frames %llu fps %.1f | dt mean %.2f sd %.2f min %.2f max %.1f ms cv %.2f | dt<=0 %llu jumps %llu | "
              ">60fps %.0f%% | boss %.0f s >60fps %.0f%% | qpc-vs-interrupt %s%.0f ppm | timer %.3f ms",
              g_clkLines, flags, (unsigned long long)w.frames, s.fps, s.meanMs, s.sdMs, s.minMs, s.maxMs, s.cv,
              (unsigned long long)w.nonPos, (unsigned long long)w.jumps, s.over60Pct, s.bossSec, s.bossOver60Pct,
              s.driftKnown ? "" : "n/a ", s.driftKnown ? s.driftPpm : 0.0, tc);
    g_clk.Begin(now, InterruptNow());
    g_clkNext = now + 30 * g_freq;
}

double Ms(int64_t ticks) { return (double)ticks * 1000.0 / (double)g_freq; }

// The per-stage wait counts (+ ms where the stage has a tick counter) since the last sample (LogHitch).
static __forceinline void FormatWaits(char (&waits)[200], const Prev& cur) {
    int w = 0;
    const bool haveTicks[kNumStages] = {false, false, false, false, g_c.w6_ticks != nullptr, g_c.gf_ticks != nullptr, g_c.ds_ticks != nullptr};
    for (int s = 1; s < kNumStages && w < (int)sizeof(waits); ++s) {
        const long n = cur.w[s] - g_prev.w[s];
        w += haveTicks[s] ? snprintf(waits + w, sizeof(waits) - w, "%s%s %ld/%.1f", s > 1 ? " " : "", kStageName[s], n, Ms(cur.wt[s] - g_prev.wt[s]))
                          : snprintf(waits + w, sizeof(waits) - w, "%s%s %ld", s > 1 ? " " : "", kStageName[s], n);
    }
}

// The two loader queues (active/pending) + inflates in flight, '-' when unknown (LogHitch).
static __forceinline void FormatLoader(int (&act)[2], int (&pend)[2], char (&ld)[80]) {
    if (dg::LoaderQueues(act, pend)) {
        char a0[24], b0[24];
        snprintf(a0, sizeof(a0), act[0] >= 0 ? "%d/%d" : "-/-", act[0], pend[0]);
        snprintf(b0, sizeof(b0), act[1] >= 0 ? "%d/%d" : "-/-", act[1], pend[1]);
        snprintf(ld, sizeof(ld), "A %s B %s infl %d", a0, b0, dg::InflatesNow());
    } else {
        snprintf(ld, sizeof(ld), "A -/- B -/- infl -");
    }
}

// #98471: the freeze into the report's per-cause totals + newest-64 detail ring (LogHitch).
static __forceinline void NoteSnapHitch(int64_t now, int64_t gap, double gapMs, double gtCpu, double prCpu, const Prev& cur, bool haveRam,
                                        const MEMORYSTATUSEX& ms2, double kMB) {
    perfsnap::HitchIn h;
    h.qpcStart = now - gap, h.qpcEnd = now;
    h.tS = Ms(now - g_t0) / 1000.0;
    h.gapMs = gapMs, h.gtCpuMs = gtCpu, h.procCores = gapMs > 0 ? prCpu / gapMs : 0.0;
    h.rdMb = (double)(cur.rdBytes - g_prev.rdBytes) / kMB, h.wrMb = (double)(cur.wrBytes - g_prev.wrBytes) / kMB;
    h.rdOps = cur.rdOps - g_prev.rdOps, h.pf = (uint64_t)(cur.faults - g_prev.faults);
    h.gfMs = g_c.gf_ticks ? Ms(cur.wt[kGF] - g_prev.wt[kGF]) : -1.0;
    h.w6Ms = g_c.w6_ticks ? Ms(cur.wt[kW6] - g_prev.wt[kW6]) : -1.0;
    h.dsMs = g_c.ds_ticks ? Ms(cur.wt[kDS] - g_prev.wt[kDS]) : -1.0;
    h.pso = cur.pjMode ? (int)(cur.pjSeen - g_prev.pjSeen) : -1;
    int la[2], lp[2];
    if (dg::LoaderQueues(la, lp)) {
        h.ldAct = (la[0] > 0 ? la[0] : 0) + (la[1] > 0 ? la[1] : 0);
        h.ldPend = (lp[0] > 0 ? lp[0] : 0) + (lp[1] > 0 ? lp[1] : 0);
    }
    h.infl = dg::InflatesNow();
    h.menu = dg::MenuOpen();
    h.pause = dg::GamePauseReason();
    h.ramLoad = haveRam ? (int)ms2.dwMemoryLoad : -1;
    perfsnap::NoteHitch(h);
}

void LogHitch(int64_t now, int64_t gap, const Prev& cur, long long maxPack, DWORD maxTid) {
    ++g_hitches;
    const double gapMs = Ms(gap);
    const double gtCpu = (double)(cur.thrCpu - g_prev.thrCpu) / 1e4;
    const double prCpu = (double)(cur.procCpu - g_prev.procCpu) / 1e4;
    char waits[200];
    FormatWaits(waits, cur);
    // engine back-end waits (bkstats: KTGL's own accumulators): cumulative delta over the gap + the last frame's snapshot
    char bk[200];
    double lf[6];
    const bool haveLf = bkstats::LastFrameWaitsMs(lf);
    if (cur.bk && g_prev.bk)
        snprintf(bk, sizeof(bk), "ecl %.1f idle %.1f recyc %.1f tok95 %.1f", cur.bkMs[0] - g_prev.bkMs[0], cur.bkMs[1] - g_prev.bkMs[1],
                 cur.bkMs[2] - g_prev.bkMs[2], cur.bkMs[3] - g_prev.bkMs[3]);
    else
        snprintf(bk, sizeof(bk), "ecl - idle - recyc - tok95 -");
    char fr[160];
    if (haveLf)
        snprintf(fr, sizeof(fr), "drain %.1f/%.1f full %.1f hw %.1f sync %.1f/%.1f", lf[0], lf[1], lf[2], lf[3], lf[4], lf[5]);
    else
        snprintf(fr, sizeof(fr), "drain - full - hw - sync -");
    char pjb[80];
    if (cur.pjMode)
        snprintf(pjb, sizeof(pjb), "pso %llu miss %llu", (unsigned long long)(cur.pjSeen - g_prev.pjSeen),
                 (unsigned long long)(cur.pjMiss - g_prev.pjMiss));
    else
        snprintf(pjb, sizeof(pjb), "pso - miss -");
    const int ls = (int)g_lastStage;
    char last[80];
    if (ls > 0 && ls < kNumStages && g_lastEnd)
        snprintf(last, sizeof(last), "%s %.1f ms end %.1f ms ago", kStageName[ls], Ms(g_lastTicks), Ms(now - g_lastEnd));
    else
        snprintf(last, sizeof(last), "- 0.0 ms end - ms ago");
    const int ms = (int)(maxPack & 15);
    char mx[80];
    if (maxPack && ms > 0 && ms < kNumStages)
        snprintf(mx, sizeof(mx), "%s %.1f ms tid %lu %s", kStageName[ms], Ms(maxPack >> 4), (unsigned long)maxTid,
                 maxTid == cur.tid ? "game" : "other");
    else
        snprintf(mx, sizeof(mx), "- 0.0 ms tid 0 -");
    int mode = -1, active = -1;
    TrainingState(&mode, &active);
    int act[2], pend[2];
    char ld[80];
    FormatLoader(act, pend, ld);
    MEMORYSTATUSEX ms2{};
    ms2.dwLength = sizeof(ms2);
    const bool haveRam = GlobalMemoryStatusEx(&ms2) != 0;
    PROCESS_MEMORY_COUNTERS pmc{};
    pmc.cb = sizeof(pmc);
    const bool havePm = GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)) != 0;
    double vu = 0, vb = 0;
    char vram[48];
    if (Vram(&vu, &vb)) snprintf(vram, sizeof(vram), "%.0f/%.0f MB", vu, vb);
    else snprintf(vram, sizeof(vram), "-/- MB");
    constexpr double kMB = 1048576.0;
    {  // #98471 (human #98443/#98445): every freeze also goes into the report's per-cause totals + newest-64 detail ring
        NoteSnapHitch(now, gap, gapMs, gtCpu, prCpu, cur, haveRam, ms2, kMB);
    }
    char vfxBuf[96] = "-";
    {
        vfxstats::Sample vs;
        if (vfxstats::ReadSample(vs, false)) {
            const uint64_t dEmit = cur.vfxEmitCalls >= g_prev.vfxEmitCalls ? cur.vfxEmitCalls - g_prev.vfxEmitCalls : 0;
            std::snprintf(vfxBuf, sizeof vfxBuf, "disp %u nodisp %u emit %llu ggrp %u gpart %u",
                          vs.disp, vs.nodisp, (unsigned long long)dEmit, vs.gpuGrp, vs.gpuPart);
        }
    }
    g_log("HITCH #%ld gap %.1f ms | gt cpu %.1f ms %.0f%% | proc cpu %.1f ms %.2f cores | pf %lu | rd %.1f MB %llu ops | wr %.1f MB | "
          "last %s | max %s | waits %s | bks %s | frame %s | pj %s | menu %d pause %d mode %d act %d | ld %s | ram %.0f/%.0f MB load %lu%% | "
          "commit %.0f/%.0f MB | ws %.0f MB | vram %s | t %.1f s | vfx %s",
          g_hitches, gapMs, gtCpu, gapMs > 0 ? gtCpu * 100.0 / gapMs : 0.0, prCpu, gapMs > 0 ? prCpu / gapMs : 0.0,
          (unsigned long)(cur.faults - g_prev.faults), (double)(cur.rdBytes - g_prev.rdBytes) / kMB,
          (unsigned long long)(cur.rdOps - g_prev.rdOps), (double)(cur.wrBytes - g_prev.wrBytes) / kMB, last, mx, waits, bk, fr, pjb,
          dg::MenuOpen() ? 1 : 0, dg::GamePauseReason(), mode, active, ld,
          haveRam ? (double)ms2.ullAvailPhys / kMB : -1.0, haveRam ? (double)ms2.ullTotalPhys / kMB : -1.0,
          haveRam ? (unsigned long)ms2.dwMemoryLoad : 0ul,
          haveRam ? (double)(ms2.ullTotalPageFile - ms2.ullAvailPageFile) / kMB : -1.0,
          haveRam ? (double)ms2.ullTotalPageFile / kMB : -1.0, havePm ? (double)pmc.WorkingSetSize / kMB : -1.0, vram,
          Ms(now - g_t0) / 1000.0, vfxBuf);
}

}  // namespace

void NoteWaitSlow(int stage, int64_t t0, int64_t t1) {
    if (stage <= 0 || stage >= kNumStages) return;
    const int64_t d = t1 - t0;
    if (d < 0) return;
    const DWORD tid = GetCurrentThreadId();
    if (tid == g_gameTid) {
        g_lastStage = stage;
        g_lastTicks = d;
        g_lastEnd = t1;
    }
    const long long pack = (long long)d << 4 | stage;
    for (long long cur = g_maxPack; (pack >> 4) > (cur >> 4); cur = g_maxPack)
        if (InterlockedCompareExchange64(&g_maxPack, pack, cur) == cur) {
            g_maxTid = tid;
            break;
        }
}

void FramesResume() {
    AcquireSRWLockExclusive(&g_lock);
    g_prev.valid = false;
    hitchwho::OnFrame(0, 0);
    ReleaseSRWLockExclusive(&g_lock);
}

void OnGamePresent(int64_t now) {
    if (!g_on || !TryAcquireSRWLockExclusive(&g_lock)) return;
    const DWORD tid = GetCurrentThreadId();
    Prev cur;
    cur.valid = true;
    cur.tid = tid;
    cur.qpc = now;
    FILETIME c, e, k, u;
    if (GetThreadTimes(GetCurrentThread(), &c, &e, &k, &u)) cur.thrCpu = Ft(k) + Ft(u);
    if (GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) cur.procCpu = Ft(k) + Ft(u);
    PROCESS_MEMORY_COUNTERS pmc{};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) cur.faults = pmc.PageFaultCount;
    IO_COUNTERS io{};
    if (GetProcessIoCounters(GetCurrentProcess(), &io)) {
        cur.rdBytes = io.ReadTransferCount;
        cur.rdOps = io.ReadOperationCount;
        cur.wrBytes = io.WriteTransferCount;
    }
    if (!g_c.w3) g_c = dg::Feed().counters;  // fixed pointers: taken once the feed is there
    cur.w[kW3] = Rd(g_c.w3), cur.w[kL1] = Rd(g_c.l1), cur.w[kF1] = Rd(g_c.f1);
    cur.w[kW6] = Rd(g_c.w6), cur.w[kGF] = Rd(g_c.gf), cur.w[kDS] = Rd(g_c.ds);
    cur.wt[kW6] = Rd(g_c.w6_ticks), cur.wt[kGF] = Rd(g_c.gf_ticks), cur.wt[kDS] = Rd(g_c.ds_ticks);
    cur.bk = bkstats::CumWaitsMs(cur.bkMs);
    cur.vfxEmitCalls = vfxstats::EmitCalls();
    N3PbPsoJournal pjs{};
    if (dg::Feed().pso_journal) dg::Feed().pso_journal(&pjs);
    cur.pjMode = pjs.mode;
    cur.pjSeen = pjs.seen;
    cur.pjMiss = pjs.hand_miss;
    const long long maxPack = InterlockedExchange64(&g_maxPack, 0);
    const DWORD maxTid = g_maxTid;
    if (g_prev.valid && g_prev.tid == tid) {
        const int64_t gap = now - g_prev.qpc;
        if (gap > g_threshTicks) LogHitch(now, gap, cur, maxPack, maxTid);
        ClockFrame(now, gap);  // #166315 CLOCK 30s line
    } else if (g_prev.valid && g_log) {
        g_log("HitchLog: game present thread %lu -> %lu", (unsigned long)g_prev.tid, (unsigned long)tid);
    }
    g_gameTid = tid;
    g_prev = cur;
    hitchwho::OnFrame(now, tid);
    ReleaseSRWLockExclusive(&g_lock);
}

void Start(const StartInfo& si) {
    g_log = si.log;
    const int on = si.iniPath ? (int)GetPrivateProfileIntW(L"Debug", L"HitchLog", 1, si.iniPath) : 1;
    int ms = si.iniPath ? (int)GetPrivateProfileIntW(L"Debug", L"HitchLogMs", 100, si.iniPath) : 100;
    if (ms < 20) ms = 20;
    if (ms > 5000) ms = 5000;
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    g_freq = f.QuadPart > 0 ? f.QuadPart : 1;
    g_threshTicks = g_freq * ms / 1000;
    g_t0 = Now();
    if (g_log) g_log("HitchLog = %d, HitchLogMs = %d%s", on, ms, on ? " (one HITCH line per game-thread present gap over the threshold)" : "");
    if (!on) return;
    hitchwho::Start(g_log, si.iniPath);
    perfsnap::SetHitchThresholdMs(ms);  // #98471: reports carry every freeze
    ClockStartLine();  // #166315 CLOCK start line (registry + cpuid, once)
    if (HANDLE h = CreateThread(nullptr, 0, AdapterThread, nullptr, 0, nullptr)) CloseHandle(h);
    InterlockedExchange(&g_on, 1);
}

bool Enabled() { return g_on != 0; }

}  // namespace hitchlog
