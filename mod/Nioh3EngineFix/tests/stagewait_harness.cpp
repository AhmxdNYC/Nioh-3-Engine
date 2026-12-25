// stagewait_harness.cpp - SJW (../perf/stagewait.*): the wake caves, every way through SjwWait, and the game's loop around it with a second
// thread that clears the flag. Built and run by run_stagewait_harness.py. Not shipped.
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <thread>
#include "../../shared/ef/stagewait.h"
#pragma comment(lib, "Synchronization.lib")
#pragma comment(lib, "winmm.lib")

extern "C" void RegsCall(uint64_t* regs, void* fn);

static int g_fail = 0;
#define CHECK(c, text) do { const bool ok_ = (c); if (!ok_) ++g_fail; printf("%s %s\n", ok_ ? "ok  " : "FAIL", text); } while (0)

alignas(64) static volatile uint8_t g_flag;
static int g_stock = 0, g_waits = 0, g_waitMs = 0;
static bool g_clearInStock = false;
static uint8_t g_workers[0x40], g_pool[0x460], g_job[0x20];
static void Stock(void* job) { if (job != g_job) ++g_fail; ++g_stock; if (g_clearInStock) g_flag = 0; }
static int __stdcall FakeWait(volatile void* a, void* v, size_t n, unsigned long ms) {
    ++g_waits;
    if (a != &g_flag || n != 1 || *static_cast<uint8_t*>(v) != 1 || ms != 1 || sjw_waiting != 1) ++g_fail;
    if (g_waitMs) Sleep(g_waitMs);
    return 0;
}
static int __stdcall RealWait(volatile void* a, void* v, size_t n, unsigned long ms) { return WaitOnAddress(a, v, n, ms); }
static void __stdcall RealWake(void* a) { WakeByAddressAll(a); }
static double Ms() { LARGE_INTEGER t, f; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f); return 1000.0 * (double)t.QuadPart / (double)f.QuadPart; }

int main() {
    using namespace stagewait;
    timeBeginPeriod(1);
    *(uint8_t**)(g_job + 8) = g_pool;
    *(uint8_t**)(g_pool + 0x440) = g_workers;
    uint32_t& workers = *(uint32_t*)(g_workers + 0x28);
    workers = 8;

    // 1. wake caves: flag cleared, al / bl = the old flag, nothing else changed, one wake call only when somebody sleeps
    Init(&g_flag, {&Stock, &FakeWait, &RealWake});
    for (int m = 0; m < 8; ++m) {
        uint64_t r[20], b[20];
        for (int i = 0; i < 20; ++i) r[i] = 0xA5A5000000000000ull + 0x1111111100ull * (i + 1);
        const int reg = m & 1 ? 7 : 0;
        memcpy(b, r, sizeof r);
        b[reg] |= m & 4 ? 1 : 0;
        g_flag = m & 4 ? 1 : 0;
        sjw_waiting = m & 2 ? 1 : 0;
        const uint64_t w = sjw_wakes;
        RegsCall(r, m & 1 ? (void*)&caveSjwWakeBL : (void*)&caveSjwWakeAL);
        char t[80];
        snprintf(t, sizeof t, "wake cave %s, sleeper %d, flag %d", m & 1 ? "bl" : "al", m >> 1 & 1, m >> 2 & 1);
        CHECK(!memcmp(r, b, sizeof r) && g_flag == 0 && sjw_wakes - w == (uint64_t)(m >> 1 & 1), t);
    }
    sjw_waiting = 0;

    // 2. ways through SjwWait: the game's function runs first, always once
    const auto go = [&](bool on, uint8_t flag, uint32_t n) { enabled = on; g_flag = flag; workers = n; g_stock = g_waits = 0; SjwWait(g_job); return g_stock == 1; };
    CHECK(go(false, 1, 8) && !g_waits, "switched off: only the game's function");
    CHECK(go(true, 0, 8) && !g_waits, "flag already clear: no sleep");
    g_clearInStock = true;
    CHECK(go(true, 1, 8) && !g_waits, "the job run here cleared the flag: no sleep");
    g_clearInStock = false;
    CHECK(go(true, 1, 2) && !g_waits && Count().few == 1, "two workers: the game's way");
    CHECK(go(true, 1, 3) && g_waits == 1 && !sjw_waiting, "three workers: one sleep");
    g_waitMs = 5;
    for (int i = 0; i < kLateLimit; ++i) go(true, 1, 8);
    CHECK(gaveUp == 1 && go(true, 1, 8) && !g_waits, "late wakes in a row: the game's way is back");
    g_waitMs = 0;
    gaveUp = 0;

    // 3. the game's loop with a real sleep; another thread clears the flag through the caves after 0..1500 us
    Init(&g_flag, {&Stock, &RealWait, &RealWake});
    workers = 8;
    for (int on = 0; on < 2; ++on) {
        enabled = on;
        std::atomic<int> turn{0};
        const int rounds = 3000;
        const Counts c0 = Count();
        std::thread clearer([&] {
            for (int i = 1; i <= rounds; ++i) {
                while (turn.load() != i) YieldProcessor();
                const double t = Ms() + (i % 16) * 0.1;
                while (Ms() < t) YieldProcessor();
                uint64_t r[20] = {};
                RegsCall(r, i & 1 ? (void*)&caveSjwWakeBL : (void*)&caveSjwWakeAL);
            }
        });
        double worst = 0, sum = 0;
        int over = 0;
        FILETIME a, b, k0, u0, k1, u1;
        g_stock = 0;
        GetThreadTimes(GetCurrentThread(), &a, &b, &k0, &u0);
        for (int i = 1; i <= rounds; ++i) {
            g_flag = 1;
            const double t0 = Ms();
            turn = i;
            while (g_flag && Ms() - t0 <= 2.0) SjwWait(g_job);
            const double d = Ms() - t0;
            sum += d;
            worst = d > worst ? d : worst;
            over += d > 2.5;
            while (g_flag) YieldProcessor();
        }
        GetThreadTimes(GetCurrentThread(), &a, &b, &k1, &u1);
        clearer.join();
        const Counts c = Count();
        const double cpu = (double)(k1.dwLowDateTime - k0.dwLowDateTime + u1.dwLowDateTime - u0.dwLowDateTime) / 1e4;
        printf("loop, switch %d: mean %.3f ms, worst %.2f ms, %d over 2.5 ms, cpu %.0f ms, game function %d times | slept %u woken %u late %u gave up %ld\n", on, sum / rounds, worst, over, cpu,
               g_stock, c.slept - c0.slept, c.woken - c0.woken, c.late - c0.late, gaveUp);
        if (on) CHECK(c.slept - c0.slept > rounds / 2u && (c.woken - c0.woken) * 10 > (c.slept - c0.slept) * 6, "most sleeps end by the wake");
    }
    printf(g_fail ? "stagewait_harness: %d FAILED\n" : "stagewait_harness: ALL OK\n", g_fail);
    return g_fail != 0;
}
