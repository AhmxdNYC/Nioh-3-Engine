// thrsched_wine_test.cpp - offline test: TSTATE census ([Profiler] ThreadState = 1) on a Wine/Proton-shaped OS. Not a game test.
// #157262: on the Ally (Proton 11) ThreadState = 1 crashed the game at the first 30 s report with "Fatal error 0x80000100"
// (EXCEPTION_WINE_STUB: GetThreadSelectedCpuSets / GetProcessDefaultCpuSets are not exported by Wine, the static import
// called Wine's stub) and printed "other 100 %" for every thread (Wine reports thread state / wait reason / context
// switches as 0) and "system -1.0 %" (no GetSystemTimes baseline before the first report).
//   thrsched_wine_test.exe sim   : Wine's answer simulated on any OS (THRSCHED_TEST_HOOKS): snapshots with state 0, no CPU-set API
//   thrsched_wine_test.exe real  : the OS's own answer (run under Proton wine on the Ally = the real Wine answer)
// Checks: two report windows complete (no stub call / crash), system CPU is a real % in the FIRST window, the busy thread's
// CPU % is real (40-110 % of a core) and the sleeping one's is ~0, and when the OS reports no states the rows say n/a
// (never "other 100.0") and the cpusets line says n/a. Prints ALL PASSED on success.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include "../../perf/thrsched.h"

static std::mutex g_mx;
static std::vector<std::string> g_lines;
static void Log(const char* fmt, ...) {
    char b[4096];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    std::lock_guard<std::mutex> l(g_mx);
    g_lines.push_back(b);
}
static unsigned long PresentTid() { return 0; }
static std::atomic<bool> g_stop{false};
static DWORD WINAPI Spin(LPVOID) {
    SetThreadDescription(GetCurrentThread(), L"[App]Game");
    volatile unsigned long long x = 0;
    while (!g_stop.load(std::memory_order_relaxed)) x = x + 1;
    return 0;
}
static DWORD WINAPI Idle(LPVOID) {
    SetThreadDescription(GetCurrentThread(), L"KIDSTaskScheduler0");
    while (!g_stop.load(std::memory_order_relaxed)) Sleep(50);
    return 0;
}
static int fails = 0;
static void Check(bool c, const char* m) {
    if (!c) {
        ++fails;
        printf("FAIL: %s\n", m);
    }
}
static int Windows() {
    std::lock_guard<std::mutex> l(g_mx);
    int n = 0;
    for (const std::string& s : g_lines)
        if (s.rfind("TSTATE: window", 0) == 0) ++n;
    return n;
}
static std::string RowFor(DWORD tid, int window) {  // the row for tid in report #window (1-based)
    std::lock_guard<std::mutex> l(g_mx);
    char key[32];
    snprintf(key, sizeof key, " %lu | cpu", (unsigned long)tid);
    int w = 0;
    for (const std::string& s : g_lines) {
        if (s.rfind("TSTATE: window", 0) == 0) ++w;
        if (w == window && s.rfind("TSTATE  ", 0) == 0 && s.find(key) != std::string::npos) return s;
    }
    return "";
}
static double CpuOf(const std::string& row, DWORD tid) {
    char key[32];
    snprintf(key, sizeof key, " %lu | cpu", (unsigned long)tid);
    const size_t k = row.find(key);
    double v = -1;
    if (k != std::string::npos) sscanf(row.c_str() + k + strlen(key), " %lf", &v);
    return v;
}

int main(int argc, char** argv) {
    const bool sim = argc > 1 && !strcmp(argv[1], "sim");
    thrsched::test::SimulateWine(sim);
    wchar_t ini[MAX_PATH];
    GetTempPathW(MAX_PATH, ini);
    wcscat(ini, sim ? L"thrsched_wine_sim.ini" : L"thrsched_wine_real.ini");
    FILE* f = _wfopen(ini, L"w");
    fprintf(f, "[Profiler]\nThreadState = 1\nThreadStateUs = 5000\nThreadStateSec = 5\nThreadStateDelaySec = 0\nThreadStateTop = 4\n"
               "[Patches]\nFpwDefaultV = 1\nFileLoadPoll = 0\nPollFix = 0\nFileLoadPrio = 0\nRTP = 0\n");  // census only: no game-code hooks in the test exe
    fclose(f);
    DWORD tSpin = 0, tIdle = 0;
    HANDLE th[2] = {CreateThread(nullptr, 0, Spin, nullptr, 0, &tSpin), CreateThread(nullptr, 0, Idle, nullptr, 0, &tIdle)};
    Sleep(300);
    thrsched::StartInfo si;
    si.log = &Log;
    si.iniPath = ini;
    si.base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    si.presentTid = &PresentTid;
    thrsched::Start(si);
    for (int i = 0; i < 300 && Windows() < 2; ++i) Sleep(100);
    Sleep(300);  // the rest of window 2's lines
    g_stop = true;
    WaitForMultipleObjects(2, th, TRUE, 5000);
    Check(Windows() >= 2, "two census reports completed (no crash at the first report)");

    bool noStates = false, setsLine = false, setsNa = false, sysOk = false, other100 = false;
    {
        std::lock_guard<std::mutex> l(g_mx);
        int w = 0;
        for (const std::string& s : g_lines) {
            if (s.rfind("TSTATE: window", 0) == 0) {
                ++w;
                const size_t k = s.find("CPU: system ");
                double v = -1;
                if (k != std::string::npos) sscanf(s.c_str() + k + 12, "%lf", &v);
                if (w == 1) sysOk = v >= 0 && v <= 100;
            }
            if (s.find("reports no thread state") != std::string::npos) noStates = true;
            if (s.rfind("TSTATE cpusets", 0) == 0) {
                setsLine = true;
                if (s.find("n/a") != std::string::npos) setsNa = true;
            }
            if (s.find("other 100.0") != std::string::npos) other100 = true;
        }
    }
    const std::string g1 = RowFor(tSpin, 2), i1 = RowFor(tIdle, 2);
    const double cg = CpuOf(g1, tSpin), ci = CpuOf(i1, tIdle);
    printf("mode %s | states reported by the OS: %s | [App]Game cpu %.1f %% | idle cpu %.1f %%\n  %s\n  %s\n", sim ? "sim" : "real",
           noStates ? "NO" : "yes", cg, ci, g1.c_str(), i1.c_str());
    Check(sysOk, "first report has a real system CPU % (not -1.0)");
    Check(cg >= 40 && cg <= 110, "busy [App]Game row: cpu 40-110 % of a core");
    Check(ci >= 0 && ci < 10, "sleeping thread row: cpu < 10 %");
    Check(setsLine, "cpusets lines logged");
    if (sim) Check(noStates && setsNa, "sim: no-states note + cpusets n/a");
    if (noStates) {
        Check(!other100, "no state: never 'other 100.0'");
        Check(g1.find("n/a") != std::string::npos && i1.find("n/a") != std::string::npos, "no state: rows say n/a");
    } else {
        Check(g1.find("| run ") != std::string::npos, "states reported: rows carry run / READY shares");
    }
    {
        std::lock_guard<std::mutex> l(g_mx);
        printf("--- log ---\n");
        for (const std::string& s : g_lines) printf("%s\n", s.c_str());
    }
    DeleteFileW(ini);
    printf(fails ? "FAILED (%d)\n" : "ALL PASSED\n", fails);
    return fails ? 1 : 0;
}
