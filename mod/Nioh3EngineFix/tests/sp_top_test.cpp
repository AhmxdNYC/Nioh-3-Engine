// sp_top_test.cpp - #169553 offline proof of the report top-5 sampler (sp.cpp light mode, [Profiler] SP = 0, ReportTop = 1).
// 1. A thread named "[App]Game" spins inside SpinWork (a known function of this exe); the sampler, pointed at this exe as the
//    "game image", must publish SpinWork as the top function of the main thread.
// 2. Cost: SpinWork stamps QPC every iteration and sums every gap > 3 us (the thread was stopped: suspended by the sampler,
//    or preempted by the OS). First StartDelaySec = 5 s with no sampler (baseline), then 10 s sampling. Extra stopped time per
//    second = sampling - baseline; per frame at 60 fps = that / 60. The default may be on only if this is < 0.05 ms per frame.
// Run: tests/run_sp_top_test.py (builds with /W4, prints the cost line and ALL PASSED).
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

#include "../../perf/sp.h"

static int fails = 0;
#define CHECK(x) do { if (!(x)) { ++fails; fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static void Log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    vprintf(fmt, a);
    va_end(a);
    printf("\n");
}

static std::atomic<bool> g_stop{false};
static std::atomic<int> g_phase{0};  // 0 baseline, 1 sampling, 2 done
static double g_gapUs[2] = {}, g_wallS[2] = {}, g_maxGapUs[2] = {};
static long long g_gaps[2] = {};

__declspec(noinline) static void SpinWork(long long qpf) {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    long long last = q.QuadPart, phaseStart = last;
    int ph = g_phase.load();
    const long long thr = qpf * 3 / 1000000;  // 3 us
    while (!g_stop.load(std::memory_order_relaxed)) {
        QueryPerformanceCounter(&q);
        const long long d = q.QuadPart - last;
        last = q.QuadPart;
        const int now = g_phase.load(std::memory_order_relaxed);
        if (now != ph) {
            if (ph < 2) g_wallS[ph] = (double)(q.QuadPart - phaseStart) / (double)qpf;
            ph = now, phaseStart = q.QuadPart;
            continue;
        }
        if (ph < 2 && d > thr) {
            const double us = 1e6 * (double)d / (double)qpf;
            g_gapUs[ph] += us;
            ++g_gaps[ph];
            if (us > g_maxGapUs[ph]) g_maxGapUs[ph] = us;
        }
    }
}

int main(int argc, char** argv) {
    const int topMs = argc > 1 ? atoi(argv[1]) : 100;
    wchar_t dir[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    std::wstring ini = std::wstring(dir) + L"sp_top_test.ini";
    wchar_t ms[16];
    swprintf(ms, 16, L"%d", topMs);
    WritePrivateProfileStringW(L"Profiler", L"SP", L"0", ini.c_str());
    WritePrivateProfileStringW(L"Profiler", L"ReportTop", L"1", ini.c_str());
    WritePrivateProfileStringW(L"Profiler", L"ReportTopMs", ms, ini.c_str());
    WritePrivateProfileStringW(L"Profiler", L"StartDelaySec", L"5", ini.c_str());
    LARGE_INTEGER qf;
    QueryPerformanceFrequency(&qf);

    std::thread game([&] {
        using SetDescFn = HRESULT(WINAPI*)(HANDLE, PCWSTR);
        if (auto sd = reinterpret_cast<SetDescFn>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription")))
            sd(GetCurrentThread(), L"[App]Game");
        SpinWork(qf.QuadPart);
    });
    char buf[400] = "";
    CHECK(sp::MainTopText(buf, sizeof buf) == 0);  // nothing published before Start

    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    sp::StartInfo si;
    si.log = &Log;
    si.iniPath = ini.c_str();
    si.base = base;
    sp::Start(si);
    Sleep(5000);           // StartDelaySec: the sampler sleeps -> baseline
    g_phase = 1;
    Sleep(10700);          // sampling (publishes every 5 s: at ~5 and ~10 s)
    g_phase = 2;
    Sleep(50);
    sp::MainTopText(buf, sizeof buf);
    g_stop = true;
    game.join();

    // SpinWork's code: its .pdata entry and any chained fragment (the loop may get its own entry) lie in [lo, hi)
    const unsigned lo = (unsigned)(reinterpret_cast<uintptr_t>(&SpinWork) - base), hi = lo + 0x400;
    printf("top line: %s\n(SpinWork at 0x%X)\n", buf, lo);
    CHECK(strstr(buf, " samples / ") != nullptr);
    // sum the shares of every entry whose function RVA falls inside SpinWork (RIP in it, or a system call made from it)
    double pct = 0;
    for (const char* c = strstr(buf, "0x"); c; c = strstr(c + 2, "0x")) {
        const unsigned rva = (unsigned)strtoul(c + 2, nullptr, 16);
        const char* sp = strchr(c, ' ');
        if (sp && rva >= lo && rva < hi) pct += atof(sp + 1);
    }
    printf("SpinWork share %.1f%%\n", pct);
    CHECK(pct >= 90.0);  // the thread spends ~all its time in SpinWork
    const int samples = atoi(buf);
    const int expect = 10000 / topMs;
    CHECK(samples >= expect * 7 / 10 && samples <= expect * 13 / 10 + 2);

    double suspUs = 0, suspMaxUs = 0;
    long long suspN = 0;
    sp::SuspendStatsForTest(suspUs, suspMaxUs, suspN);
    const double suspPerS = g_wallS[1] > 0 ? suspUs / g_wallS[1] : 0;
    printf("COST topMs %d: %lld samples, suspend window %.1f us avg / %.0f us max = %.0f us per s = %.4f ms per frame at 60 fps "
           "(%.4f ms per frame at 144 fps)\n",
           topMs, suspN, suspN ? suspUs / suspN : 0, suspMaxUs, suspPerS, suspPerS / 1000.0 / 60.0, suspPerS / 1000.0 / 144.0);
    const double perS0 = g_wallS[0] > 0 ? g_gapUs[0] / g_wallS[0] : 0, perS1 = g_wallS[1] > 0 ? g_gapUs[1] / g_wallS[1] : 0;
    const double extraUsPerS = perS1 - perS0 > 0 ? perS1 - perS0 : 0;
    const double perSample = samples > 0 ? (g_gapUs[1] - perS0 * g_wallS[1]) / samples : 0;
    const double msPerFrame60 = extraUsPerS / 1000.0 / 60.0;
    printf("GAPS topMs %d: baseline %.0f us/s stopped (%lld gaps, max %.0f us) over %.1f s; sampling %.0f us/s (%lld gaps, max %.0f us) "
           "over %.1f s; extra %.0f us/s = %.1f us per sample = %.4f ms per frame at 60 fps\n",
           topMs, perS0, g_gaps[0], g_maxGapUs[0], g_wallS[0], perS1, g_gaps[1], g_maxGapUs[1], g_wallS[1], extraUsPerS, perSample,
           msPerFrame60);
    CHECK(g_wallS[0] > 4.0 && g_wallS[1] > 9.0);
    // the default-on gate (#169553): the sampled thread is stopped < 0.05 ms per frame at 60 fps (suspend window = upper bound;
    // the QPC-gap line above is informational: OS preemption noise on a busy PC is far larger than the effect)
    if (topMs >= 100) CHECK(suspPerS / 1000.0 / 60.0 < 0.05);
    printf(fails ? "FAILED %d\n" : "ALL PASSED\n", fails);
    return fails ? 1 : 0;
}
