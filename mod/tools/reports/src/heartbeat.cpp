// heartbeat.cpp - see heartbeat.h (#192866).
#include "heartbeat.h"
#include "report_files.h"

#ifndef NOMINMAX
#define NOMINMAX  // osd.h uses std::min / std::max
#endif
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include "../../../shared/codepatch.h"  // FreezeGuard

#include <cstdio>
#include <cstring>

#include "heartbeat_core.h"
#include "stall_calc.h"
#include "stallip_calc.h"  // #292: where the busiest thread spins during a STALL
#include "../../../common/ownthreads.h"
#include "../../../n3engine/src/core_api.h"
#include "../../../shared/abi/gamestate_abi.h"
#include "../../../shared/abi/present_abi.h"
#include "../../../shared/abi/probe_abi.h"
#include "../../../shared/loader_ctx.h"
#include "../../../shared/ef_ctx_keys.h"
#include "../../../shared/st_ctx_keys.h"

namespace heartbeat {
namespace {
using namespace hbcore;

void (*g_log)(const char*, ...) = nullptr;
const Nioh3CoreApi* g_core = nullptr;

// ---- what other modules know: each one may be missing (then "-", or "unknown") ----
template <class T>
const T* Service(const char* name) { return static_cast<const T*>(N3SvcGet(g_core, name, 1)); }
int64_t Ctx(const char* key, int64_t none) { return g_core ? g_core->ctx_get(key, none) : none; }
int PauseReason() {  // N3GS_REASON_*; the live stop bytes when the Game State tool took no sample yet
    const auto* gs = Service<N3GameStateApi>(N3_GAMESTATE_SVC);
    N3GameState s = {sizeof s};
    if (gs && gs->get(&s) && s.age_ms < 5000) return s.reason;
    const int32_t f = gs ? gs->stop_flags() : -1;
    return f < 0 ? N3GS_REASON_UNKNOWN : f & N3GS_STOP_LOADING ? N3GS_REASON_LOADING : f & N3GS_STOP_PAUSED ? N3GS_REASON_PAUSED : N3GS_REASON_NONE;
}
int MenuOpen() {
    const int64_t open = Ctx(N3CTX_EF_MENU_OPEN, -1);
    return open < 0 ? -1 : open ? 1 : 0;
}
bool LastFrame(float& ms, int& ageMs) {  // the profiler's (Diagnostics)
    const auto* pb = Service<N3ProbeApi>(N3_PROBE_SVC);
    const N3ProbeSink* s = pb ? pb->sink() : nullptr;
    int32_t a = 0;
    if (!N3_SVC_HAS(s, N3ProbeSink, last_frame) || !s->last_frame(&ms, &a)) return false;
    ageMs = a;
    return true;
}
int64_t LastPresent() {
    const auto* pr = Service<N3PresentApi>(N3_PRESENT_SVC);
    return N3_SVC_HAS(pr, N3PresentApi, last_present) ? pr->last_present() : 0;
}
// The level load Diagnostics sees running: number 0 = none. false = not known (it is off or not installed).
bool CurrentLoad(uint32_t& number, uint32_t& ageMs) {
    const auto* pb = Service<N3ProbeApi>(N3_PROBE_SVC);
    const N3ProbeSink* s = pb ? pb->sink() : nullptr;
    return N3_SVC_HAS(s, N3ProbeSink, current_load) && s->current_load(&number, &ageMs) != 0;
}

char g_ring[kSlots][kRec];        // same bytes as the file body (crash report reads this, never the file)
volatile LONG g_written = 0;      // lines written in total
HANDLE g_file = INVALID_HANDLE_VALUE;
char g_start[24];                 // "YYYY-MM-DD hh:mm:ss" of this session
volatile LONG g_exited = 0;
volatile LONG g_started = 0;

char g_prev[kFileBytes];          // previous session's file, read once at Start
bool g_prevOk = false, g_prevExited = false;
uint32_t g_prevWritten = 0;

// ---- thread table (heartbeat thread only) ----
constexpr int kMaxThreads = 512;
constexpr DWORD kRefreshMs = 5000;
struct Thr {
    DWORD tid;
    HANDLE h;
    ULONGLONG last;               // kernel + user, 100 ns
    char name[kNameLen];
    bool seen;
};
Thr g_thr[kMaxThreads];
int g_nThr = 0;
using GetDescFn = HRESULT(WINAPI*)(HANDLE, PWSTR*);
GetDescFn g_getDesc = nullptr;

ULONGLONG U64(const FILETIME& f) { return ((ULONGLONG)f.dwHighDateTime << 32) | f.dwLowDateTime; }

ULONGLONG ThreadTime(HANDLE h) {
    FILETIME c, e, k, u;
    return GetThreadTimes(h, &c, &e, &k, &u) ? U64(k) + U64(u) : 0;
}

void NameOf(HANDLE h, char* out) {
    out[0] = 0;
    if (!g_getDesc) return;
    PWSTR w = nullptr;
    if (SUCCEEDED(g_getDesc(h, &w)) && w) {
        char b[96] = {};
        if (w[0]) WideCharToMultiByte(CP_UTF8, 0, w, -1, b, (int)sizeof b - 1, nullptr, nullptr);
        CleanName(b, out);
        LocalFree(w);
    }
}

// Re-reads the process thread list: keeps cached handles (and their last CPU time), opens new threads, closes gone ones.
void Refresh() {
    for (int i = 0; i < g_nThr; ++i) g_thr[i].seen = false;
    // #913: own-process walk (ownthreads.h) instead of a system-wide Toolhelp snapshot every 5 s. Same thread set.
    const bool complete = ownthreads::ForEach([](DWORD tid, HANDLE) {
        int i = 0;
        while (i < g_nThr && g_thr[i].tid != tid) ++i;
        if (i < g_nThr) { g_thr[i].seen = true; return; }
        if (g_nThr >= kMaxThreads) return;
        HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, tid);
        if (!h) return;
        Thr& t = g_thr[g_nThr++];
        t.tid = tid;
        t.h = h;
        t.last = ThreadTime(h);   // first delta = CPU since this refresh, not the thread's whole life
        t.seen = true;
        NameOf(h, t.name);
    });
    if (!complete) return;  // partial list: keep every cached thread rather than drop live ones
    int n = 0;
    for (int i = 0; i < g_nThr; ++i) {
        if (g_thr[i].seen) { g_thr[n++] = g_thr[i]; continue; }
        CloseHandle(g_thr[i].h);
    }
    g_nThr = n;
}

// ---- GH #291 STALL lines (stall_calc.h): thread states + load state while no game frame comes for 30 s+ ----
// SYSTEM_PROCESS_INFORMATION / SYSTEM_THREAD_INFORMATION (x64), only the fields read here
constexpr ULONG kSpiNext = 0x00, kSpiThreads = 0x04, kSpiHardFaults = 0x10, kSpiPid = 0x50, kSpiSize = 0x100;
constexpr ULONG kStiSize = 0x50, kStiTid = 0x30, kStiState = 0x44, kStiWait = 0x48;
using NtQsiFn = LONG(NTAPI*)(ULONG, PVOID, ULONG, PULONG);
struct Io {
    ULONGLONG rd = 0, rdOps = 0, proc = 0, wall = 0;  // bytes, ops, process CPU (100 ns), GetTickCount64
    DWORD faults = 0;
};
Io g_io[32];                // one per heartbeat second (ring), for the 30 s before a stall line
uint32_t g_ioN = 0;
stall::Watch g_watch;
stall::LoadWatch g_lwatch;  // GH #299: STALL rounds during a long loading screen, frames or not
stall::LoadCount g_loads;
ULONGLONG g_upStart = 0;
Io g_ioRound;               // at the previous stall round
ULONG g_hardRound = 0;      // process hard faults at the previous round
stall::Thr g_st[kMaxThreads];
void* g_spi = nullptr;      // SystemProcessInformation buffer (heartbeat thread only)
ULONG g_spiCap = 0;

Io ReadIo() {
    Io o;
    IO_COUNTERS ic{};
    if (GetProcessIoCounters(GetCurrentProcess(), &ic)) o.rd = ic.ReadTransferCount, o.rdOps = ic.ReadOperationCount;
    FILETIME c, e, k, u;
    if (GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) o.proc = U64(k) + U64(u);
    PROCESS_MEMORY_COUNTERS pm{};
    pm.cb = sizeof pm;
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &pm, sizeof pm)) o.faults = pm.PageFaultCount;
    o.wall = GetTickCount64();
    return o;
}

// Fills g_st[i].state / .wait from one system snapshot; returns this process's hard faults (0 = unknown)
ULONG ReadStates(int n) {
    static NtQsiFn qsi = (NtQsiFn)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQuerySystemInformation");
    if (!qsi) return 0;
    for (int tries = 0; tries < 4; ++tries) {
        ULONG need = 0;
        if (g_spi) {
            const LONG st = qsi(5, g_spi, g_spiCap, &need);  // SystemProcessInformation
            if (st >= 0) break;
            if (st != (LONG)0xC0000004) return 0;  // not STATUS_INFO_LENGTH_MISMATCH
            VirtualFree(g_spi, 0, MEM_RELEASE);
            g_spi = nullptr;
        }
        g_spiCap = (need > g_spiCap ? need : g_spiCap ? g_spiCap * 2 : (1u << 20)) + (256u << 10);
        if (g_spiCap > (64u << 20)) return 0;
        g_spi = VirtualAlloc(nullptr, g_spiCap, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!g_spi) return 0;
        if (tries == 3) return 0;
    }
    if (!g_spi) return 0;
    const uint8_t* p = (const uint8_t*)g_spi;
    const uint8_t* end = p + g_spiCap;
    const uintptr_t me = GetCurrentProcessId();
    for (;;) {
        if (p + kSpiSize > end) return 0;
        uintptr_t pid;
        memcpy(&pid, p + kSpiPid, sizeof pid);
        ULONG next, nt, hard;
        memcpy(&next, p + kSpiNext, 4);
        memcpy(&nt, p + kSpiThreads, 4);
        memcpy(&hard, p + kSpiHardFaults, 4);
        if (pid == me) {
            const uint8_t* t = p + kSpiSize;
            for (ULONG j = 0; j < nt && t + kStiSize <= end; ++j, t += kStiSize) {
                uintptr_t tid;
                ULONG st, wr;
                memcpy(&tid, t + kStiTid, sizeof tid);
                memcpy(&st, t + kStiState, 4);
                memcpy(&wr, t + kStiWait, 4);
                for (int i = 0; i < n; ++i)
                    if (g_st[i].tid == (unsigned long)tid) {
                        g_st[i].state = (int)st;
                        g_st[i].wait = (int)wr;
                        break;
                    }
            }
            return hard;
        }
        if (!next) return 0;
        p += next;
    }
}

int SampleIps(DWORD tid, stallip::Hit* hits, int* tried);  // #292, below
// One round of STALL lines (kind 1 = first, 2 = still). pct = each tracked thread's CPU over the last heartbeat second.
// loadNo > 0 (GH #299): a long-load round - the first line names the load and its age instead of the no-frame age, the round
// tag is "L<n>"; ageMs is then the newest frame's age (-1 = unknown).
void StallRound(int kind, bool frameKnown, int ageMs, const float* pct, uint32_t loadNo = 0, int loadAgeMs = 0) {
    if (!g_log) return;
    const int n = g_nThr;
    for (int i = 0; i < n; ++i) {
        g_st[i] = stall::Thr{};
        g_st[i].tid = g_thr[i].tid;
        memcpy(g_st[i].name, g_thr[i].name, stall::kNameLen < kNameLen ? stall::kNameLen : kNameLen);
        g_st[i].name[stall::kNameLen - 1] = 0;
        g_st[i].pct = pct[i];
    }
    const ULONG hard = ReadStates(n);
    const Io now = ReadIo();
    const Io from = kind == 1 ? g_io[g_ioN >= 32 ? g_ioN % 32 : 0] : g_ioRound;  // the oldest of the last 32 s, or the previous round
    const ULONG hard0 = kind == 1 ? 0 : g_hardRound;
    g_ioRound = now;
    g_hardRound = hard;
    const double wallS = from.wall && now.wall > from.wall ? (double)(now.wall - from.wall) / 1000.0 : 0.0;
    // pause (3 = loading) and menu: -1 = nobody can say
    // load state: the loader queues + inflates (LoadStats; - when off), the PSO boot list
    char ld[96] = "loader -";
    {
        const int64_t a = Ctx(N3CTX_ST_LOAD_A, N3ST_LOAD_NONE), b = Ctx(N3CTX_ST_LOAD_B, N3ST_LOAD_NONE);
        if (a >= 0 || b >= 0)
            snprintf(ld, sizeof ld, "loader A %d/%d B %d/%d infl %d", N3StLoadAct(a), N3StLoadPend(a), N3StLoadAct(b), N3StLoadPend(b),
                     (int)Ctx(N3CTX_ST_INFLATES, -1));
    }
    const int64_t ps = Ctx(N3CTX_EF_PSO_BOOT, 0);
    char pso[96];
    if (ps & 1)
        snprintf(pso, sizeof pso, "pso boot %s %llu creates%s", ps & 2 ? "done" : "running", (unsigned long long)(ps >> 8),
                 ps & 4 ? " (list running)" : "");
    else
        snprintf(pso, sizeof pso, "pso -");
    char tag[16];
    if (loadNo) snprintf(tag, sizeof tag, "L%d", g_lwatch.rounds);
    else snprintf(tag, sizeof tag, "%d", g_watch.rounds);
    char head[96];
    if (loadNo)
        snprintf(head, sizeof head, "load #%u running for %.0f s, newest frame %.1f s ago", (unsigned)loadNo, loadAgeMs / 1000.0,
                 frameKnown && ageMs >= 0 ? ageMs / 1000.0 : -1.0);
    else
        snprintf(head, sizeof head, "no game frame for %.0f s (%s)", ageMs / 1000.0,
                 frameKnown ? "since the last one" : "none yet since the mod started");
    g_log("STALL: #%s %s | pause %d menu %d | %s | %s | %.0fs: rd %.1f MB %llu ops, faults %lu hard %lu, cpu %.2f cores", tag, head,
          PauseReason(), MenuOpen(), ld, pso, wallS, from.wall ? (double)(now.rd - from.rd) / 1048576.0 : 0.0,
          (unsigned long long)(from.wall ? now.rdOps - from.rdOps : 0), (unsigned long)(from.wall ? now.faults - from.faults : 0),
          (unsigned long)(hard >= hard0 ? hard - hard0 : 0),
          wallS > 0 ? (double)(now.proc - from.proc) / 1e7 / wallS : 0.0);
    char b[300];
    stall::StateLine(b, 280, g_st, n);
    g_log("STALL: #%s %s", tag, b);
    stall::BusyLine(b, 280, g_st, n, 5, 5);
    g_log("STALL: #%s %s", tag, b);
    // #292: where the busiest thread spins (a few ip samples, module+offset); only when one is busy enough
    const int ti = stallip::PickTarget(g_st, n, GetCurrentThreadId());
    if (ti >= 0) {
        stallip::Hit hits[stallip::kSamples];
        int tried = 0;
        const int got = SampleIps(g_st[ti].tid, hits, &tried);
        stallip::Line(b, 280, g_st[ti], hits, got, tried);
        g_log("STALL: #%s %s", tag, b);
    }
}

// #292: kSamples instruction pointers of thread `tid`, each resolved to module+offset (+ the first Nioh3 return address on the
// stack when the ip is outside the game). Guards: never this thread; SuspendThread .. ResumeThread holds ONLY kernel calls
// (GetThreadContext, ReadProcessMemory into a buffer allocated before) - no heap, no loader lock while the target is stopped -
// and ResumeThread always follows a successful SuspendThread. FreezeGuard: the target may be a patch
// writer that has us suspended. Resolution (module lookups, .pdata) runs after the resume.
int SampleIps(DWORD tid, stallip::Hit* hits, int* tried) {
    *tried = 0;
    if (!tid || tid == GetCurrentThreadId()) return 0;
    HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_LIMITED_INFORMATION, FALSE, tid);
    if (!h) return 0;
    static uint8_t stack[stallip::kStackCopy];  // heartbeat thread only
    const uintptr_t game = (uintptr_t)GetModuleHandleW(nullptr);
    const uintptr_t gameEnd = game + ((const IMAGE_NT_HEADERS64*)(game + ((const IMAGE_DOS_HEADER*)game)->e_lfanew))->OptionalHeader.SizeOfImage;
    int n = 0;
    for (int s = 0; s < stallip::kSamples; ++s) {
        if (s) Sleep(stallip::kGapMs);
        ++*tried;
        alignas(16) CONTEXT ctx{};
        ctx.ContextFlags = CONTEXT_CONTROL;
        SIZE_T got = 0;
        BOOL ok;
        {
            const codepatch::FreezeGuard freeze(250);  // short: a sample is not worth a late STALL line
            if (!freeze || SuspendThread(h) == (DWORD)-1) continue;
            ok = GetThreadContext(h, &ctx);
            if (ok && !ReadProcessMemory(GetCurrentProcess(), (LPCVOID)ctx.Rsp, stack, sizeof stack, &got)) got = 0;
            ResumeThread(h);
        }
        if (!ok) continue;
        stallip::Hit& o = hits[n++];
        o = stallip::Hit{};
        const uintptr_t ip = (uintptr_t)ctx.Rip;
        HMODULE m = nullptr;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)ip, &m) && m) {
            wchar_t wp[MAX_PATH];
            char ap[MAX_PATH * 2];
            const DWORD l = GetModuleFileNameW(m, wp, MAX_PATH);
            if (l && l < MAX_PATH && WideCharToMultiByte(CP_UTF8, 0, wp, -1, ap, (int)sizeof ap, nullptr, nullptr) > 0)
                stallip::BaseName(ap, o.mod, sizeof o.mod);
            o.off = (uint32_t)(ip - (uintptr_t)m);
        } else {
            snprintf(o.mod, sizeof o.mod, "?");
            o.off = (uint32_t)(ip & 0xFFFFFFFFu);
        }
        DWORD64 imgBase = 0;
        if (ip >= game && ip < gameEnd) {
            if (const PRUNTIME_FUNCTION f = RtlLookupFunctionEntry((DWORD64)ip, &imgBase, nullptr)) o.fn = f->BeginAddress;
            continue;
        }
        for (SIZE_T at = 0; at + 8 <= got; at += 8) {  // first game return address on the copied stack
            uintptr_t v;
            memcpy(&v, stack + at, 8);
            if (v < game + 6 || v >= gameEnd) continue;
            uint8_t pre[6];
            SIZE_T r = 0;
            if (ReadProcessMemory(GetCurrentProcess(), (LPCVOID)(v - 6), pre, 6, &r) && r == 6 && stallip::EndsInCall(pre)) {
                o.caller = (uint32_t)(v - game);
                break;
            }
        }
    }
    CloseHandle(h);
    return n;
}

void WriteAt(long long off, const void* p, DWORD n) {
    if (g_file == INVALID_HANDLE_VALUE) return;
    OVERLAPPED ov{};
    ov.Offset = (DWORD)off;
    ov.OffsetHigh = (DWORD)(off >> 32);
    DWORD w = 0;
    WriteFile(g_file, p, n, &w, &ov);  // synchronous handle: OVERLAPPED only carries the offset
}

void WriteHeader() {
    char h[kHdr + 1];
    FormatHeader((uint32_t)g_written, GetCurrentProcessId(), g_start, g_exited != 0, h);
    WriteAt(0, h, kHdr);
}

// Which of the other tools' values stay unknown this session. Once, when every module is loaded: before that "missing" could be wrong.
void SayMissing() {
    static bool said = false;
    if (said || !Ctx(N3CTX_LOADER_DONE, 0)) return;
    said = true;
    if (!g_log) return;
    if (!Service<N3GameStateApi>(N3_GAMESTATE_SVC)) g_log("HEARTBEAT: the GameState tool is missing: loading and pause stay unknown");
    if (!Service<N3PresentApi>(N3_PRESENT_SVC)) g_log("HEARTBEAT: the Present tool is missing: no frame times from it");
    if (!Service<N3ProbeApi>(N3_PROBE_SVC)) g_log("HEARTBEAT: the Probe tool is missing: no frame times from Diagnostics");
}

DWORD WINAPI Loop(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    using SetDescFn = HRESULT(WINAPI*)(HANDLE, PCWSTR);
    if (auto sd = (SetDescFn)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription"))
        sd(GetCurrentThread(), L"Nioh3Reports heartbeat");
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const int cpus = (int)si.dwNumberOfProcessors;
    FILETIME c, e, k, u, si0, sk0, su0;
    LARGE_INTEGER qf, q;
    QueryPerformanceFrequency(&qf);
    QueryPerformanceCounter(&q);
    const double qpcTo100ns = 1e7 / (double)(qf.QuadPart > 0 ? qf.QuadPart : 1);
    LONGLONG q0 = q.QuadPart;  // monotonic wall clock (a system clock change must not fake a gap)
    ULONGLONG proc0 = 0, sIdle0 = 0, sBusy0 = 0;
    if (GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) proc0 = U64(k) + U64(u);
    if (GetSystemTimes(&si0, &sk0, &su0)) sIdle0 = U64(si0), sBusy0 = U64(sk0) + U64(su0);
    Refresh();
    ULONGLONG lastRefresh = GetTickCount64(), next = lastRefresh + 1000;
    g_upStart = lastRefresh;
    static float pct1[kMaxThreads];  // each tracked thread's CPU over the last second (STALL lines)
    for (;;) {
        const ULONGLONG nowT = GetTickCount64();
        if (nowT < next) { Sleep((DWORD)(next - nowT)); continue; }
        next += 1000;
        if (next < nowT) next = nowT + 1000;  // fell behind (stall): no burst of catch-up lines
        if (nowT - lastRefresh >= kRefreshMs) { Refresh(); lastRefresh = nowT; }
        SayMissing();

        Sample s;
        SYSTEMTIME st;
        GetLocalTime(&st);
        s.y = st.wYear, s.mo = st.wMonth, s.d = st.wDay, s.h = st.wHour, s.mi = st.wMinute, s.s = st.wSecond, s.ms = st.wMilliseconds;
        s.seq = (uint32_t)g_written;
        QueryPerformanceCounter(&q);
        const double dq = (double)(q.QuadPart - q0) * qpcTo100ns;
        q0 = q.QuadPart;
        const ULONGLONG dWall = dq >= 1.0 ? (ULONGLONG)dq : 1;  // 100 ns units, like the CPU times
        s.gapMs = (int)(dWall / 10000);
        s.cpus = cpus;
        if (GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) {
            const ULONGLONG p = U64(k) + U64(u);
            s.cpuPct = (float)(100.0 * (double)(p - proc0) / (double)dWall);
            proc0 = p;
        }
        if (GetSystemTimes(&si0, &sk0, &su0)) {  // kernel time includes idle
            const ULONGLONG idle = U64(si0), busy = U64(sk0) + U64(su0);
            const ULONGLONG dTot = busy - sBusy0, dIdle = idle - sIdle0;
            if (dTot) s.sysPct = (float)(100.0 * (double)(dTot - (dIdle < dTot ? dIdle : dTot)) / (double)dTot);
            sIdle0 = idle, sBusy0 = busy;
        }
        s.nThreads = g_nThr;
        for (int i = 0; i < g_nThr; ++i) {
            const ULONGLONG t = ThreadTime(g_thr[i].h);
            const ULONGLONG d = t > g_thr[i].last ? t - g_thr[i].last : 0;
            g_thr[i].last = t;
            const float pct = (float)(100.0 * (double)d / (double)dWall);
            pct1[i] = pct;
            int at = s.nTop < kTop ? s.nTop : kTop;  // insertion into the top-3, highest first
            while (at > 0 && s.top[at - 1].pct < pct) --at;
            if (at >= kTop) continue;
            for (int j = (s.nTop < kTop ? s.nTop : kTop - 1); j > at; --j) s.top[j] = s.top[j - 1];
            s.top[at].tid = g_thr[i].tid;
            s.top[at].pct = pct;
            memcpy(s.top[at].name, g_thr[i].name, kNameLen);
            if (s.nTop < kTop) ++s.nTop;
        }
        PROCESS_MEMORY_COUNTERS_EX pm{};
        pm.cb = sizeof pm;
        if (K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&pm, sizeof pm))
            s.privMB = pm.PrivateUsage >> 20, s.wsMB = pm.WorkingSetSize >> 20;
        MEMORYSTATUSEX ms{};
        ms.dwLength = sizeof ms;
        if (GlobalMemoryStatusEx(&ms)) {
            s.availMB = ms.ullAvailPhys >> 20, s.totalMB = ms.ullTotalPhys >> 20, s.memLoad = ms.dwMemoryLoad;
            s.commitLimitMB = ms.ullTotalPageFile >> 20;
            s.commitMB = (ms.ullTotalPageFile - ms.ullAvailPageFile) >> 20;
        }
        s.frame = LastFrame(s.frameMs, s.frameAgeMs);
        // GH #291: a stretch without a game frame -> STALL lines (thread states, load state), and one when frames resume
        g_io[g_ioN++ % 32] = ReadIo();
        {
            // the game's frames (perfsnap, Diagnostics), else the newest Present (Present tool). Neither seen yet: no STALL lines
            // (perfsnap / the osd hook may simply be off, and a stall before the first frame is the boot itself).
            bool fk = s.frame;
            int age = s.frameAgeMs;
            if (!fk) {
                const int64_t lp = LastPresent();
                if (lp) {
                    LARGE_INTEGER qn;
                    QueryPerformanceCounter(&qn);
                    const double a = (double)(qn.QuadPart - lp) * 1000.0 / (double)(qf.QuadPart > 0 ? qf.QuadPart : 1);
                    fk = true;
                    age = a < 0 ? 0 : a > 2e9 ? 2000000000 : (int)a;
                }
            }
            const int ev = fk ? g_watch.Tick(true, age, (uint32_t)(nowT - g_upStart)) : 0;
            if (ev == 1 || ev == 2) StallRound(ev, true, age, pct1);
            else if (ev == 3 && g_log)
                g_log("STALL: frames back after %.0f s without one (%d round(s) of STALL lines)", g_watch.maxAge / 1000.0,
                      g_watch.rounds);
            // GH #299: a loading screen past 60 s, frames flowing or not (the no-frame rounds above already sample a frozen one)
            uint32_t ln = 0, lage = 0, myLn = 0, myAge = 0;
            g_loads.Tick(PauseReason() == N3GS_REASON_LOADING, nowT, myLn, myAge);
            if (!CurrentLoad(ln, lage)) ln = myLn, lage = myAge;  // the "-- loading times --" number, else this count
            const int lev = g_lwatch.Tick(ln, (int)lage);
            if ((lev == 1 || lev == 2) && !g_watch.on) StallRound(lev, fk, fk ? age : -1, pct1, ln, (int)lage);
            else if (lev == 3 && g_log)
                g_log("STALL: load #%u ended after %.0f s (%d round(s) of long-load STALL lines)", (unsigned)g_lwatch.endedLoad,
                      g_lwatch.endedAge / 1000.0, g_lwatch.endedRounds);
        }

        char line[kRec + 1];
        FormatRecord(s, line);
        memcpy(g_ring[SlotOf(s.seq)], line, kRec);
        InterlockedIncrement(&g_written);
        WriteAt(SlotOffset(s.seq), line, kRec);
        WriteHeader();
    }
}

}  // namespace

void Start(const StartInfo& info) {
    g_log = info.log;
    g_core = info.core;
    if (InterlockedCompareExchange(&g_started, 1, 0) != 0) return;
    const int on = info.iniPath ? (int)GetPrivateProfileIntW(L"Debug", L"Heartbeat", 1, info.iniPath) : 1;
    if (!on) {
        if (g_log) g_log("HEARTBEAT: off ([Debug] Heartbeat = 0)");
        return;
    }
    if (!info.dir) return;
    wchar_t cur[MAX_PATH * 2], prev[MAX_PATH * 2];
    swprintf(cur, MAX_PATH * 2, L"%s" N3RP_FILES L"heartbeat.txt", info.dir);
    swprintf(prev, MAX_PATH * 2, L"%s" N3RP_FILES L"heartbeat-prev.txt", info.dir);

    // previous session: keep its ring for the menu Report and say in the log how it ended
    HANDLE pf = CreateFileW(cur, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (pf != INVALID_HANDLE_VALUE) {
        DWORD got = 0;
        const BOOL rd = ReadFile(pf, g_prev, kFileBytes, &got, nullptr);
        CloseHandle(pf);
        g_prevOk = rd && got == (DWORD)kFileBytes && ParseHeader(g_prev, got, g_prevWritten, g_prevExited) && g_prevWritten > 0;
        MoveFileExW(cur, prev, MOVEFILE_REPLACE_EXISTING);
        if (g_prevOk && g_log) {
            char last[kRec + 8];
            Render(g_prev + kHdr, g_prevWritten, 1, false, last, sizeof last);
            for (size_t l = strlen(last); l && (last[l - 1] == '\r' || last[l - 1] == '\n'); --l) last[l - 1] = 0;
            g_log("HEARTBEAT: previous session %s after %lu lines; its last line:%s", g_prevExited ? "exited cleanly" :
                  "ended WITHOUT a clean exit (crash, hang, kill or power loss)", (unsigned long)g_prevWritten, last);
        }
    }

    SYSTEMTIME st;
    GetLocalTime(&st);
    snprintf(g_start, sizeof g_start, "%04u-%02u-%02u %02u:%02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    for (int i = 0; i < kSlots; ++i) {
        memset(g_ring[i], ' ', kRec);
        g_ring[i][kRec - 2] = '\r';
        g_ring[i][kRec - 1] = '\n';
    }
    g_file = CreateFileW(cur, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr);
    if (g_file == INVALID_HANDLE_VALUE) {
        if (g_log) g_log("HEARTBEAT: cannot create %ls (error %lu); in-memory ring only (crash report)", cur, GetLastError());
    } else {
        static char init[kFileBytes];  // full size up front: later writes never extend the file (no size/metadata change)
        FormatHeader(0, GetCurrentProcessId(), g_start, false, init);
        memcpy(init + kHdr, g_ring, sizeof g_ring);
        WriteAt(0, init, kFileBytes);
    }
    g_getDesc = (GetDescFn)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetThreadDescription");
    if (HANDLE h = CreateThread(nullptr, 64 * 1024, Loop, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr)) CloseHandle(h);
    if (g_log) g_log("HEARTBEAT: on, 1 line/s to %ls (ring of %d lines, write-through)", cur, kSlots);
}

void Stop() {
    if (!g_started || g_file == INVALID_HANDLE_VALUE) return;
    InterlockedExchange(&g_exited, 1);
    WriteHeader();
}

size_t Text(char* out, size_t cap, bool previous) {
    if (!out || !cap) return 0;
    out[0] = 0;
    if (!previous) return Render(&g_ring[0][0], (uint32_t)g_written, kSlots, true, out, cap);
    if (!g_prevOk) return 0;
    const int head = snprintf(out, cap, "  (%s; %lu lines written in total)\r\n",
                              g_prevExited ? "it exited cleanly" : "it ended WITHOUT a clean exit: crash, hang, kill or power loss",
                              (unsigned long)g_prevWritten);
    if (head <= 0 || (size_t)head >= cap) { out[0] = 0; return 0; }
    return (size_t)head + Render(g_prev + kHdr, g_prevWritten, kSlots, false, out + head, cap - (size_t)head);
}

}  // namespace heartbeat
