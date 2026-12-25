// hitchwho.cpp - [Debug] HitchWho, see hitchwho.h. A thread is stopped only for a few kernel calls (context + a copy of its stack top),
// only during a freeze, and never by two of our modules at once (FreezeGuard).
#include <windows.h>
#include <tlhelp32.h>

#include "../shared/codepatch.h"  // FreezeGuard
#include "dg_feed.h"
#include "hitchwho.h"
#include "hitchwho_calc.h"

namespace hitchwho {
namespace {

constexpr int kAfterMs = 250, kPollMs = 25, kWindowMs = 50;
void (*g_log)(const char*, ...) = nullptr;
volatile LONG g_on = 0;
volatile LONG64 g_last = 0;
volatile LONG g_tid = 0;
Thr g_t[kMaxThreads];
uint64_t g_cpu[kMaxThreads];
uint8_t g_stack[4096];

uint64_t Cpu(HANDLE h) {
    FILETIME c, e, k, u;
    if (!GetThreadTimes(h, &c, &e, &k, &u)) return 0;
    return ((uint64_t)k.dwHighDateTime << 32 | k.dwLowDateTime) + ((uint64_t)u.dwHighDateTime << 32 | u.dwLowDateTime);
}

void Name(HANDLE h, char* out, int cap) {
    using Fn = HRESULT(WINAPI*)(HANDLE, PWSTR*);
    static const Fn get = reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(L"kernelbase.dll"), "GetThreadDescription"));
    PWSTR w = nullptr;
    out[0] = 0;
    if (!get || FAILED(get(h, &w)) || !w) return;
    if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, out, cap, nullptr, nullptr)) out[cap - 1] = 0;
    LocalFree(w);
}

// "1A74BE0" in the game, "ntdll+166464" elsewhere; false = not in a module
bool Place(uintptr_t at, char* out, size_t cap) {
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(at), &m) || !m)
        return false;
    const unsigned rva = (unsigned)(at - reinterpret_cast<uintptr_t>(m));
    if (m == GetModuleHandleW(nullptr)) return snprintf(out, cap, "%X", rva) > 0;
    char p[MAX_PATH] = "";
    GetModuleFileNameA(m, p, MAX_PATH);
    const char* b = strrchr(p, '\\');
    b = b ? b + 1 : p;
    const char* dot = strrchr(b, '.');
    return snprintf(out, cap, "%.*s+%X", dot ? (int)(dot - b) : (int)strlen(b), b, rva) > 0;
}

void Stack(DWORD tid, char* out, size_t cap) {
    out[0] = 0;
    HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tid);
    if (!h) return;
    alignas(16) CONTEXT c{};
    c.ContextFlags = CONTEXT_CONTROL;
    SIZE_T got = 0;
    BOOL ok = FALSE;
    {
        const codepatch::FreezeGuard freeze(100);
        if (freeze && SuspendThread(h) != (DWORD)-1) {
            ok = GetThreadContext(h, &c);  // only kernel calls until ResumeThread: no heap, no loader lock
            const auto at = reinterpret_cast<LPCVOID>(c.Rsp);
            const SIZE_T page = 0x1000 - (c.Rsp & 0xFFF);  // near the end of the stack only the rest of this page can be read
            if (ok && !ReadProcessMemory(GetCurrentProcess(), at, g_stack, sizeof g_stack, &got) &&
                !ReadProcessMemory(GetCurrentProcess(), at, g_stack, page, &got)) got = 0;
            ResumeThread(h);
        }
    }
    CloseHandle(h);
    if (!ok) return;
    size_t w = 0;
    char p[60];
    if (Place(c.Rip, p, sizeof p)) w = (size_t)snprintf(out, cap, "%s", p);
    int n = 1;
    for (SIZE_T o = 0; o + 8 <= got && n < kFrames + 1 && w + 2 < cap; o += 8) {
        uintptr_t v;
        uint8_t b[7];
        SIZE_T r = 0;
        memcpy(&v, g_stack + o, 8);
        MEMORY_BASIC_INFORMATION mi{};
        if (v < 0x10000 || !VirtualQuery(reinterpret_cast<LPCVOID>(v), &mi, sizeof mi) || mi.State != MEM_COMMIT || !(mi.Protect & 0xF0)) continue;
        if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(v - 7), b, 7, &r) || r != 7 || !EndsInCall(b) || !Place(v, p, sizeof p)) continue;
        const size_t len = strlen(p) + 1;
        if (w + len >= cap) break;
        w += (size_t)snprintf(out + w, cap - w, "<%s", p);
        ++n;
    }
}

DWORD WINAPI Watch(LPVOID) {
    LARGE_INTEGER f, now;
    QueryPerformanceFrequency(&f);
    int64_t handled = 0;
    int lines = 0;
    static char line[1000];
    for (;;) {
        Sleep(kPollMs);
        QueryPerformanceCounter(&now);
        const int64_t last = InterlockedCompareExchange64(&g_last, 0, 0);
        if (!Due(now.QuadPart, last, handled, f.QuadPart * kAfterMs / 1000, lines)) continue;
        handled = last;
        if (Take(line, sizeof line, (DWORD)g_tid, (double)(now.QuadPart - last) * 1000.0 / (double)f.QuadPart, dg::GamePauseReason())) {
            ++lines;
            g_log("%s", line);
        }
    }
}

}  // namespace

bool Take(char* out, size_t cap, DWORD mainTid, double gapMs, int pause) {
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (s == INVALID_HANDLE_VALUE) return false;
    static HANDLE h[kMaxThreads];
    const DWORD pid = GetCurrentProcessId(), self = GetCurrentThreadId();
    THREADENTRY32 e{};
    e.dwSize = sizeof e;
    int n = 0;
    for (BOOL ok = Thread32First(s, &e); ok && n < kMaxThreads; ok = Thread32Next(s, &e)) {
        if (e.th32OwnerProcessID != pid || e.th32ThreadID == self) continue;
        HANDLE t = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, e.th32ThreadID);
        if (!t) continue;
        g_t[n] = Thr{};
        g_t[n].tid = e.th32ThreadID;
        g_cpu[n] = Cpu(t);
        h[n++] = t;
    }
    CloseHandle(s);
    Sleep(kWindowMs);
    for (int i = 0; i < n; ++i) {
        g_t[i].cpuMs = (double)(Cpu(h[i]) - g_cpu[i]) / 1e4;
        Name(h[i], g_t[i].name, sizeof g_t[i].name);
        CloseHandle(h[i]);
    }
    int pick[kMaxShown];
    const int k = Pick(g_t, n, mainTid, pick);
    for (int i = 0; i < k; ++i) Stack(g_t[pick[i]].tid, g_t[pick[i]].stack, sizeof g_t[0].stack);
    return Line(out, cap, g_t, n, pick, k, gapMs, kWindowMs, pause) > 0;
}

void OnFrame(int64_t qpc, DWORD tid) {
    if (!g_on) return;
    g_tid = (LONG)tid;
    InterlockedExchange64(&g_last, qpc);
}

void Start(void (*log)(const char*, ...), const wchar_t* iniPath) {
    g_log = log;
    if (!log || !iniPath || GetPrivateProfileIntW(L"Debug", L"HitchWho", 0, iniPath) != 1) return;
    HANDLE t = CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr);
    if (!t) return;
    SetThreadPriority(t, THREAD_PRIORITY_ABOVE_NORMAL);
    CloseHandle(t);
    InterlockedExchange(&g_on, 1);
    log("HitchWho = 1 (one HITCHWHO line while no frame comes for %d ms: who is busy, where the main and the logic threads stand)", kAfterMs);
}

}  // namespace hitchwho
