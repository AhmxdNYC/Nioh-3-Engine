// hitchwho_test.cpp - the HITCHWHO line on real threads of this process: over 200 of them, a logic thread that waits, one that is busy.
#include <windows.h>
#include <cstdio>
#include <cstring>
#include "../dg_feed.h"
#include "../hitchwho.h"
#include "../hitchwho_calc.h"
namespace dg { int GamePauseReason() { return 0; } }
static int bad = 0;
#define CHECK(c, what) do { if (!(c)) { ++bad; printf("FAIL %s\n", what); } } while (0)
static HANDLE g_stop;
static volatile LONG g_spin = 1, g_ticks = 0;
static DWORD WINAPI Wait(LPVOID) { WaitForSingleObject(g_stop, INFINITE); return 0; }
static DWORD WINAPI Spin(LPVOID) { while (g_spin) InterlockedIncrement(&g_ticks); return 0; }
static HANDLE Make(LPTHREAD_START_ROUTINE f, const wchar_t* name) {
    HANDLE h = CreateThread(nullptr, 65536, f, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (name) SetThreadDescription(h, name);
    return h;
}
static char g_got[1100];
static volatile LONG g_lines = 0;
static void Log(const char* f, ...) {
    va_list a; va_start(a, f); char b[1100]; vsnprintf(b, sizeof b, f, a); va_end(a);
    if (!strncmp(b, "HITCHWHO", 8)) { strcpy_s(g_got, b); InterlockedIncrement(&g_lines); }
}
int main() {
    using namespace hitchwho;
    CHECK(!Due(1000, 0, 0, 250, 0) && !Due(1000, 800, 0, 250, 0) && Due(1000, 700, 0, 250, 0), "only after the wait");
    CHECK(!Due(1000, 700, 700, 250, 0) && !Due(1000, 700, 0, 250, kLinesMax), "once per freeze, and an end");
    Thr t[4]; int pick[kMaxShown];
    t[0].tid = 1; t[1].tid = 2; t[1].cpuMs = 9; t[2].tid = 3; strcpy_s(t[2].name, "KIDSTaskScheduler0"); t[3].tid = 4;
    CHECK(Pick(t, 4, 1, pick) == 3 && pick[0] == 0 && pick[1] == 2 && pick[2] == 1, "main, logic, busiest; an idle one is left out");
    char tiny[130];
    for (auto& x : t) strcpy_s(x.stack, "ntdll+1<2");
    CHECK(Line(tiny, sizeof tiny, t, 4, pick, 3, 300, 50, 0) >= 1 && strlen(tiny) < sizeof tiny, "a full line keeps whole entries");

    g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE h[210]; int n = 0;
    for (int i = 0; i < 205; ++i) h[n++] = Make(Wait, nullptr);
    h[n++] = Make(Wait, L"KIDSTaskScheduler0"); h[n++] = Make(Wait, L"KIDSTaskScheduler1"); h[n++] = Make(Spin, L"Busy one");
    HANDLE m = h[n++] = Make(Wait, L"[App]Game");
    Sleep(100);
    char line[1000];
    CHECK(Take(line, sizeof line, GetThreadId(m), 300, 0), "a line");
    printf("%s\n", line);
    CHECK(strstr(line, "KIDSTaskScheduler0") && strstr(line, "[App]Game") && strstr(line, "Busy one"), "names the main, the logic and the busy thread");
    CHECK(strstr(line, "KIDSTaskScheduler0") && strstr(line, "and 1 more"), "logic threads at the same place share an entry");
    CHECK(strstr(line, "ntdll+"), "says where they wait");
    const LONG a = g_ticks; Sleep(50);
    CHECK(g_ticks != a, "the sampled thread runs on");

    wchar_t dir[MAX_PATH], ini[MAX_PATH];
    GetTempPathW(MAX_PATH, dir); swprintf_s(ini, L"%shitchwho_%lu.ini", dir, GetCurrentProcessId());
    LARGE_INTEGER q;
    Start(&Log, ini);  // no key: off
    QueryPerformanceCounter(&q); OnFrame(q.QuadPart, GetThreadId(m)); Sleep(500);
    CHECK(!g_lines, "off by default");
    WritePrivateProfileStringW(L"Debug", L"HitchWho", L"1", ini);
    Start(&Log, ini);
    for (int i = 0; i < 20; ++i) { QueryPerformanceCounter(&q); OnFrame(q.QuadPart, GetThreadId(m)); Sleep(20); }
    CHECK(!g_lines, "frames come: nothing");
    Sleep(900);
    CHECK(g_lines == 1 && strstr(g_got, "KIDSTaskScheduler0"), "one line for one freeze");
    OnFrame(0, 0); Sleep(500);
    CHECK(g_lines == 1, "start over: no line");
    DeleteFileW(ini);
    g_spin = 0; SetEvent(g_stop);
    for (int i = 0; i < n; ++i) WaitForSingleObject(h[i], 5000);
    printf("hitchwho_test: %s\n", bad ? "FAILED" : "ALL PASSED");
    return bad ? 1 : 0;
}
