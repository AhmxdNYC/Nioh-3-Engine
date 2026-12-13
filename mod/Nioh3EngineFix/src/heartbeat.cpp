// heartbeat.cpp - see heartbeat.h (#192866).
#include "heartbeat.h"

#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>

#include <cstdio>
#include <cstring>

#include "heartbeat_core.h"
#include "perfsnap.h"

namespace heartbeat {
namespace {
using namespace hbcore;

void (*g_log)(const char*, ...) = nullptr;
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
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    const DWORD pid = GetCurrentProcessId();
    for (int i = 0; i < g_nThr; ++i) g_thr[i].seen = false;
    THREADENTRY32 te;
    te.dwSize = sizeof te;
    for (BOOL ok = Thread32First(snap, &te); ok; te.dwSize = sizeof te, ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid) continue;
        int i = 0;
        while (i < g_nThr && g_thr[i].tid != te.th32ThreadID) ++i;
        if (i < g_nThr) { g_thr[i].seen = true; continue; }
        if (g_nThr >= kMaxThreads) continue;
        HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, te.th32ThreadID);
        if (!h) continue;
        Thr& t = g_thr[g_nThr++];
        t.tid = te.th32ThreadID;
        t.h = h;
        t.last = ThreadTime(h);   // first delta = CPU since this refresh, not the thread's whole life
        t.seen = true;
        NameOf(h, t.name);
    }
    CloseHandle(snap);
    int n = 0;
    for (int i = 0; i < g_nThr; ++i) {
        if (g_thr[i].seen) { g_thr[n++] = g_thr[i]; continue; }
        CloseHandle(g_thr[i].h);
    }
    g_nThr = n;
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

DWORD WINAPI Loop(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    using SetDescFn = HRESULT(WINAPI*)(HANDLE, PCWSTR);
    if (auto sd = (SetDescFn)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription"))
        sd(GetCurrentThread(), L"Nioh3EngineFix heartbeat");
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
    for (;;) {
        const ULONGLONG nowT = GetTickCount64();
        if (nowT < next) { Sleep((DWORD)(next - nowT)); continue; }
        next += 1000;
        if (next < nowT) next = nowT + 1000;  // fell behind (stall): no burst of catch-up lines
        if (nowT - lastRefresh >= kRefreshMs) { Refresh(); lastRefresh = nowT; }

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
        s.frame = perfsnap::LastFrame(s.frameMs, s.frameAgeMs);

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
    if (InterlockedCompareExchange(&g_started, 1, 0) != 0) return;
    const int on = info.iniPath ? (int)GetPrivateProfileIntW(L"Debug", L"Heartbeat", 1, info.iniPath) : 1;
    if (!on) {
        if (g_log) g_log("HEARTBEAT: off ([Debug] Heartbeat = 0)");
        return;
    }
    wchar_t dir[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW((HMODULE)info.selfModule, dir, MAX_PATH * 2);
    if (!n || n >= MAX_PATH * 2) return;
    while (n && dir[n - 1] != L'\\' && dir[n - 1] != L'/') --n;
    dir[n] = 0;
    wchar_t cur[MAX_PATH * 2], prev[MAX_PATH * 2];
    swprintf(cur, MAX_PATH * 2, L"%sNioh3EngineFix-heartbeat.txt", dir);
    swprintf(prev, MAX_PATH * 2, L"%sNioh3EngineFix-heartbeat-prev.txt", dir);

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
