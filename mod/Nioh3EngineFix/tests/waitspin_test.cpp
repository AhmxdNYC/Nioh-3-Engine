// waitspin_test - shared/ef/waitspin.h: when a wait of MW / AW may check for a while before it sleeps, and that both rounds stay correct with it.
// waitspin_test --time prints how long a short wait takes with and without the check on this PC (a measurement, no pass or fail).
#include "../../perf/meshletwait.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <thread>

static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); ++fails; } else printf("ok   %s\n", m); } while (0)

static uint64_t t_idle = 0, t_all = 0;
static int t_looks = 0;
static BOOL WINAPI Times(LPFILETIME i, LPFILETIME k, LPFILETIME u) {
    ++t_looks;
    i->dwLowDateTime = (DWORD)t_idle; i->dwHighDateTime = (DWORD)(t_idle >> 32);
    k->dwLowDateTime = (DWORD)t_all; k->dwHighDateTime = (DWORD)(t_all >> 32);
    *u = {};
    return TRUE;
}

static void Time(bool spin, int waitUs, meshletwait::TaskState& s, double tsc) {
    waitspin::budget = spin ? (LONG64)(50 * tsc) : 0;
    waitspin::gate.allowed = 1; waitspin::gate.free = 1; waitspin::gate.next = MAXLONG64;
    waitspin::spinAw.rest = 0;
    alignas(64) static volatile LONG task = 0;
    alignas(64) static std::atomic<int> go{0};
    alignas(64) static volatile LONG64 cleared = 0;
    double sum = 0;
    const int n = 2000;
    go = 0;
    std::thread worker([&] {
        for (int i = 1; i <= n; ++i) {
            while (go.load() != i) _mm_pause();
            const uint64_t t0 = __rdtsc();
            while ((double)(__rdtsc() - t0) < waitUs * tsc) _mm_pause();
            cleared = (LONG64)__rdtsc();
            InterlockedAnd(&task, ~1L);
            s.Complete(&task);
        }
    });
    for (int i = 1; i <= n; ++i) {
        task = 1;
        go = i;
        while (task & 1) s.Round(&task);
        sum += (double)((LONG64)__rdtsc() - cleared) / tsc;
        Sleep(0);
    }
    worker.join();
    printf("wait of %d us, %s: goes on %.1f us after the work is done\n", waitUs, spin ? "check first " : "sleep at once", sum / n);
}

int main(int argc, char** argv) {
    HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
    auto wait = reinterpret_cast<meshletwait::WaitFn>(GetProcAddress(kb, "WaitOnAddress"));
    auto wake = reinterpret_cast<meshletwait::WakeFn>(GetProcAddress(kb, "WakeByAddressAll"));
    const double tsc = waitspin::TscPerUs();
    if (argc > 1 && !strcmp(argv[1], "--time")) {
        meshletwait::TaskState s; s.wait = wait; s.wake = wake; s.enabled = true;
        for (int us : {5, 20, 40, 200}) { Time(false, us, s, tsc); Time(true, us, s, tsc); }
        return 0;
    }
    {   // the load: 12 processors; 2 free ones switch it on, under 1 switches it off
        waitspin::Load l;
        CHECK(l.Look(600, 1200, 12, 12, false) && l.freeCpus == 6.0, "half idle on 12: free");
        CHECK(!l.Look(150, 1200, 12, 12, false), "1.5 idle: not switched on");
        CHECK(l.Look(150, 1200, 12, 12, true), "1.5 idle: stays on");
        CHECK(!l.Look(90, 1200, 12, 12, true), "0.9 idle: off");
        CHECK(!l.Look(800, 1200, 12, 4, true) && l.freeCpus == 0.0, "8 idle, but 8 are not ours: not free");
        CHECK(!l.Look(0, 0, 12, 12, true) && !l.Look(5, 4, 12, 12, true) && !l.Look(1, 2, 0, 0, true), "no or bad numbers: not free");
    }
    {   // the gate: nothing without permission, first look only takes the numbers, then ten looks a second
        waitspin::Gate g; g.times = &Times; g.cpus = g.own = 8;
        t_idle = 100; t_all = 1000;
        CHECK(!g.Free() && t_looks == 0, "not allowed: never looks");
        g.allowed = 1;
        CHECK(!g.Free() && t_looks == 1, "first look: no answer yet");
        CHECK(!g.Free() && t_looks == 1, "not due: no second look");
        t_idle += 500; t_all += 1000; g.next = 0;
        CHECK(g.Free() && t_looks == 2, "half idle: free");
        t_all += 1000; g.next = 0;
        CHECK(!g.Free() && t_looks == 3, "all busy: sleep");
    }
    {   // one kind of wait: hits keep it going, misses rest it, and it starts again
        waitspin::Spin s;
        int asked = 0;
        CHECK(!s.Try(0, [&] { ++asked; return true; }) && asked == 0, "budget 0: nothing checked");
        for (int i = 0; i < 200; ++i) s.Try(1, [&] { ++asked; return true; });
        CHECK(asked == 200 && s.hits == 200 && s.rest == 0, "hits: every wait is checked");
        waitspin::Spin m;
        asked = 0;
        for (int i = 0; i < 64; ++i) m.Try(1, [&] { ++asked; return false; });
        CHECK(asked == 64 && m.rest == 512, "misses: the checks rest");
        for (int i = 0; i < 512; ++i) m.Try(1, [&] { ++asked; return true; });
        CHECK(asked == 64 && m.rest == 0, "512 waits without a check");
        CHECK(m.Try(1, [&] { ++asked; return true; }) && asked == 65, "then they are tried again");
    }
    {   // who may
        waitspin::Pc p; p.few = 4; p.phys = 6;
        CHECK(!waitspin::WhyNot(p, false), "6 cores, own graphics card: yes");
        CHECK(waitspin::WhyNot(p, true) != nullptr, "integrated graphics: no");
        p.phys = 4; CHECK(waitspin::WhyNot(p, false) != nullptr, "4 cores: no");
        p.phys = 8; p.wine = true; CHECK(waitspin::WhyNot(p, false) != nullptr, "Proton: no");
    }
    {   // both rounds: the check ends a wait without the sleep, a longer wait still sleeps, off = as before
        static int slept = 0;
        static meshletwait::WaitFn real = wait;
        const auto counted = [](volatile VOID* a, PVOID c, SIZE_T n, DWORD ms) -> BOOL { ++slept; return real(a, c, n, ms); };
        meshletwait::State mw; mw.wait = counted; mw.wake = wake; mw.enabled = true;
        meshletwait::TaskState aw; aw.wait = counted; aw.wake = wake; aw.enabled = true;
        waitspin::gate.allowed = 1; waitspin::gate.free = 1; waitspin::gate.next = MAXLONG64;
        alignas(4) volatile LONG task = 1;
        alignas(4) volatile uint8_t flag = 1;
        waitspin::budget = 0; aw.Round(&task); mw.Round(&flag);
        CHECK(slept == 2, "off: both sleep at once");
        waitspin::budget = (LONG64)(20 * tsc); aw.Round(&task); mw.Round(&flag);
        CHECK(slept == 4 && task == 1 && flag == 1, "nothing happens during the check: both sleep, neither is changed");
        waitspin::gate.free = 0; aw.Round(&task); mw.Round(&flag);
        CHECK(slept == 6 && waitspin::spinAw.tries == 1 && waitspin::spinMw.tries == 1, "all processors busy: no check");
        waitspin::gate.free = 1; waitspin::budget = (LONG64)(500000 * tsc);
        std::thread a([&] { Sleep(5); InterlockedAnd(&task, ~1L); aw.Complete(&task); Sleep(5); mw.Complete(&flag); });
        aw.Round(&task); const bool okA = !(task & 1);
        mw.Round(&flag);
        a.join();
        CHECK(okA && !flag && slept == 6, "done during the check: no sleep");
        waitspin::budget = (LONG64)(5 * tsc);
        long bad = 0;
        for (int i = 0; i < 20000; ++i) {
            task = 1; flag = 1;
            static std::atomic<int> turn{0};
            static std::thread* w = nullptr;
            if (!w) w = new std::thread([&] { for (int k = 1; k <= 20000; ++k) { while (turn.load() != k) _mm_pause(); InterlockedAnd(&task, ~1L); aw.Complete(&task); mw.Complete(&flag); } });
            turn = i + 1;
            while (task & 1) aw.Round(&task);
            while (flag) mw.Round(&flag);
            if (i == 19999) { w->join(); delete w; w = nullptr; }
            bad += (task & 1) || flag;
        }
        CHECK(!bad && !aw.errors && !mw.errors, "20000 waits against a second thread: every one ends");
    }
    printf(fails ? "waitspin_test: %d FAILED\n" : "waitspin_test: ALL PASS\n", fails);
    return fails ? 1 : 0;
}
