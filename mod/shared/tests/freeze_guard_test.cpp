// freeze_guard_test.cpp - codepatch.h FreezeGuard: modules that patch code at the same time must not freeze each other for good.
// And two modules that patch different bytes of one page without stopping any thread must not lock the page under each other: "page" mode
// (an access violation without the guard). "wait" mode: every one of those writers waits, page still locked, while another module patches.
// The work runs in a child process: a deadlock stops every thread there, a watchdog thread too. The parent kills it and fails.
// Usage: freeze_guard_test.exe (freeze_mod.dll and its copy freeze_mod2.dll next to it).
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "../freeze_guard.h"

static int g_fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); std::fflush(stdout); ++g_fails; } } while (0)

struct Mod {
    int (*write)(uint8_t*, const uint8_t*, size_t);
    int (*write2)(uint8_t*, uint8_t*, const uint8_t*);
    int (*fault)(uint8_t*);
    void (*die)();
    int (*tryGuard)(DWORD);
    int (*patch)(int, uint8_t*, const uint8_t*, const uint8_t*);
};
template <class F>
static void Get(HMODULE m, const char* n, F& f) { f = reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(m, n))); }
static bool Load(const char* name, Mod& m) {
    char p[MAX_PATH];
    GetModuleFileNameA(nullptr, p, MAX_PATH);
    if (char* s = strrchr(p, '\\')) s[1] = 0;
    strcat_s(p, name);
    HMODULE h = LoadLibraryA(p);
    if (!h) return false;
    Get(h, "ModWrite", m.write), Get(h, "ModWrite2", m.write2), Get(h, "ModFault", m.fault);
    Get(h, "ModDieHolding", m.die), Get(h, "ModTryGuard", m.tryGuard), Get(h, "ModPatch", m.patch);
    return m.patch && m.write && m.write2 && m.fault && m.die && m.tryGuard;
}

static Mod g_mod[2];
static uint8_t* g_page;  // one code page: every writer below patches its own functions in it
static volatile LONG g_stop = 0, g_bad = 0, g_failedWrites = 0;
static volatile LONG64 g_calls = 0;
constexpr int kWriters = 4, kRounds = 40;

static void Code(uint8_t* c, uint32_t v) { c[0] = 0xB8; memcpy(c + 1, &v, 4); }  // mov eax, v (a ret follows)
static uint8_t* Fn(int i) { return g_page + 64 * i + 13; }                       // across a 16-byte line

static DWORD WINAPI Caller(void*) {
    while (!g_stop) {
        for (int i = 0; i < 2 * kWriters; ++i) {
            const int v = reinterpret_cast<int (*)()>(Fn(i))();
            if (v != 1 && v != 2) InterlockedIncrement(&g_bad);
        }
        InterlockedIncrement64(&g_calls);
    }
    return 0;
}
static DWORD WINAPI Writer(void* p) {
    const int w = (int)(intptr_t)p;
    const Mod& m = g_mod[w & 1];
    for (int r = 0; r < kRounds; ++r) {
        uint8_t b[5];
        Code(b, r & 1 ? 1 : 2);
        if (!(r & 2 ? m.write2(Fn(2 * w), Fn(2 * w + 1), b) : m.write(Fn(2 * w), b, 5))) InterlockedIncrement(&g_failedWrites);
    }
    return 0;
}
static DWORD WINAPI Die(void*) { g_mod[0].die(); return 0; }

static int Child() {
    CHECK(Load("freeze_mod.dll", g_mod[0]));
    CHECK(Load("freeze_mod2.dll", g_mod[1]));
    CHECK(g_mod[0].write != g_mod[1].write);
    if (g_fails) return 1;
    g_page = static_cast<uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    for (int i = 0; i < 2 * kWriters; ++i) Code(Fn(i), 1), Fn(i)[5] = 0xC3;
    DWORD old;
    VirtualProtect(g_page, 4096, PAGE_EXECUTE_READ, &old);
    HANDLE callers[2], t[kWriters];
    for (HANDLE& h : callers) h = CreateThread(nullptr, 0, Caller, nullptr, 0, nullptr);
    for (int i = 0; i < kWriters; ++i) t[i] = CreateThread(nullptr, 0, Writer, (void*)(intptr_t)i, 0, nullptr);
    WaitForMultipleObjects(kWriters, t, TRUE, INFINITE);
    CHECK(g_failedWrites == 0);
    MEMORY_BASIC_INFORMATION mbi;
    VirtualQuery(g_page, &mbi, sizeof mbi);
    CHECK(mbi.Protect == PAGE_EXECUTE_READ);  // nobody saved another writer's unlocked state as the old one

    // a write that faults: refused, every thread runs again, the guard is free for the other module
    CHECK(g_mod[0].fault(reinterpret_cast<uint8_t*>(0x10)) == 0);
    LONG64 before = g_calls;
    for (int i = 0; i < 100 && g_calls < before + 10; ++i) Sleep(10);
    CHECK(g_calls >= before + 10);
    HANDLE w = CreateThread(nullptr, 0, Writer, (void*)1, 0, nullptr);
    WaitForSingleObject(w, INFINITE);
    CHECK(g_failedWrites == 0);

    // a thread that dies with the guard: the other module gets it
    HANDLE d = CreateThread(nullptr, 0, Die, nullptr, 0, nullptr);
    WaitForSingleObject(d, INFINITE);
    CHECK(g_mod[1].tryGuard(1000) == 1);
    uint8_t b[5];
    Code(b, 2);
    CHECK(g_mod[1].write(Fn(0), b, 5) == 1);

    g_stop = 1;
    WaitForMultipleObjects(2, callers, TRUE, INFINITE);
    CHECK(g_bad == 0);
    CHECK(g_calls > 0);
    std::printf("%d writers x %d rounds in two modules, %lld caller loops, %ld bad\n", kWriters, kRounds, (long long)g_calls, (long)g_bad);
    return g_fails != 0;
}

// ---- writers that stop no thread, on one page ----
static bool LoadBoth() { return Load("freeze_mod.dll", g_mod[0]) && Load("freeze_mod2.dll", g_mod[1]); }
static uint8_t* LockedPage() {
    uint8_t* p = static_cast<uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    memset(p, 0xCC, 4096);
    DWORD old;
    VirtualProtect(p, 4096, PAGE_EXECUTE_READ, &old);
    return p;
}
static DWORD ProtOf(void* p) {
    MEMORY_BASIC_INFORMATION mbi{};
    VirtualQuery(p, &mbi, sizeof mbi);
    return mbi.Protect;
}
constexpr int kHows = 5, kPageRounds = 20000;
static uint8_t* Spot(int i) { return g_page + 64 * i + (i % kHows == 1 ? 12 : 16); }  // PatchSpin's straddles two 16-byte windows
static DWORD WINAPI PageWriter(void* v) {
    const int i = (int)(intptr_t)v;
    uint8_t now[8], b[8];
    memcpy(now, Spot(i), 8);
    for (int r = 0; r < kPageRounds; ++r) {
        memset(b, r & 1 ? 0x90 : 0xCC, 8);
        if (!g_mod[i / kHows].patch(i % kHows, Spot(i), now, b)) InterlockedIncrement(&g_failedWrites);
        memcpy(now, b, 8);
    }
    return 0;
}
static int PageChild() {
    CHECK(LoadBoth());
    if (g_fails) return 1;
    g_page = LockedPage();
    HANDLE t[2 * kHows];
    for (int i = 0; i < 2 * kHows; ++i) t[i] = CreateThread(nullptr, 0, PageWriter, (void*)(intptr_t)i, 0, nullptr);
    WaitForMultipleObjects(2 * kHows, t, TRUE, INFINITE);
    CHECK(g_failedWrites == 0);
    CHECK(ProtOf(g_page) == PAGE_EXECUTE_READ);
    std::printf("one page, two modules x %d writers x %d rounds: %ld failed\n", kHows, kPageRounds, (long)g_failedWrites);
    return g_fails != 0;
}
static int WaitChild() {
    CHECK(LoadBoth());
    if (g_fails) return 1;
    g_page = LockedPage();
    for (int how = 0; how < kHows; ++how) {
        static int s_how;
        static volatile LONG s_done;
        s_how = how, s_done = 0;
        HANDLE t;
        bool waited, locked;
        {
            const codepatch::FreezeGuard other;  // a third module at work
            CHECK(static_cast<bool>(other));
            t = CreateThread(nullptr, 0, [](void*) -> DWORD {
                uint8_t now[8], b[8] = {0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
                memcpy(now, Spot(s_how), 8);
                const int ok = g_mod[0].patch(s_how, Spot(s_how), now, b);
                InterlockedExchange(&s_done, 1);
                return ok;
            }, nullptr, 0, nullptr);
            waited = WaitForSingleObject(t, 200) == WAIT_TIMEOUT && !s_done;
            locked = ProtOf(g_page) == PAGE_EXECUTE_READ && Spot(how)[0] == 0xCC;
        }
        DWORD ok = 0;
        WaitForSingleObject(t, INFINITE), GetExitCodeThread(t, &ok), CloseHandle(t);
        if (!waited || !locked || !ok || Spot(how)[0] != 0x90)
            std::printf("FAIL writer %d: waited %d, page locked and untouched %d, wrote after %lu\n", how, waited, locked, ok), ++g_fails;
    }
    return g_fails != 0;
}

static int Run(const char* mode);
int main(int argc, char** argv) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);  // the child inherits it: a crash there is a result, not a window
    if (argc > 1 && !strcmp(argv[1], "child")) return Child();
    if (argc > 1 && !strcmp(argv[1], "page")) return PageChild();
    if (argc > 1 && !strcmp(argv[1], "wait")) return WaitChild();
    int bad = 0;
    for (const char* mode : {"child", "page", "wait"}) bad += Run(mode);
    std::printf("freeze_guard_test: %s\n", bad ? "FAIL" : "PASS");
    return bad != 0;
}
static int Run(const char* mode) {
    char exe[MAX_PATH], cmd[MAX_PATH + 16];
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    std::snprintf(cmd, sizeof cmd, "\"%s\" %s", exe, mode);
    STARTUPINFOA si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessA(exe, cmd, nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) return std::printf("FAIL: no child\n"), 1;
    DWORD code = 1;
    if (WaitForSingleObject(pi.hProcess, 120000) != WAIT_OBJECT_0) {
        TerminateProcess(pi.hProcess, 1);
        std::printf("FAIL %s: deadlock (the child made no end in 120 s)\n", mode);
    } else {
        GetExitCodeProcess(pi.hProcess, &code);
        if (code) std::printf("FAIL %s: exit code %08lX%s\n", mode, code, code == 0xC0000005 ? " (access violation)" : "");
    }
    return code != 0;
}
