// waitspin.h - MW / AW: a short check before the sleep, but only while a processor is free (also asked by WG_Auto).
// A thread that sleeps costs the kernel a round trip and the wake latency of the core (some 5 to 50 us). On a PC with a free processor a
// short PAUSE loop meets most short waits without it; on a PC where every processor has work the loop would only take time from the thread
// it waits for. So the choice follows the load of the PC, read ten times a second by the waiting threads themselves (no thread of its own).
// Never on few cores, under Proton or on an integrated graphics card (shared power): there every wait stays exactly as it was.
#pragma once
#include <windows.h>
#include <intrin.h>
#include <cstdint>

namespace waitspin {

// How many logical processors have been idle over the last look, with a dead band so the answer does not flicker.
// idle / total = 100 ns ticks since the last look, summed over all processors. cpus = processors of the PC, own = the ones this process may use:
// processors it may not use do not count as free.
struct Load {
    static constexpr double kOn = 2.0, kOff = 1.0;
    double freeCpus = 0;
    bool Look(uint64_t idle, uint64_t total, int cpus, int own, bool was) {
        if (!total || idle > total || cpus <= 0 || own <= 0) { freeCpus = 0; return false; }
        freeCpus = (double)idle / (double)total * cpus - (cpus - own);
        return freeCpus >= (was ? kOff : kOn);
    }
};

struct Gate {
    volatile LONG allowed = 0;   // this PC may spin at all (cores, Proton, graphics card)
    volatile LONG free = 0;      // the last look found a free processor
    volatile LONG64 next = 0;    // GetTickCount64 of the next look
    uint64_t idle0 = 0, total0 = 0;
    Load load;
    using TimesFn = BOOL(WINAPI*)(LPFILETIME, LPFILETIME, LPFILETIME);
    TimesFn times = &GetSystemTimes;
    int cpus = 0, own = 0;

    static uint64_t U(const FILETIME& f) { return ((uint64_t)f.dwHighDateTime << 32) | f.dwLowDateTime; }
    void Look() {
        FILETIME i, k, u;
        if (!times(&i, &k, &u)) { InterlockedExchange(&free, 0); return; }
        const uint64_t idle = U(i), total = U(k) + U(u);  // kernel time includes the idle time
        const bool first = !total0;
        const bool f = !first && load.Look(idle - idle0, total - total0, cpus, own, free != 0);
        idle0 = idle; total0 = total;
        InterlockedExchange(&free, f ? 1 : 0);
    }
    // Any thread. One of them takes the look when it is due, the others use the last answer.
    bool Free() {
        if (!allowed) return false;
        const LONG64 now = (LONG64)GetTickCount64(), due = next;
        if (now >= due && InterlockedCompareExchange64(&next, now + 1000, due) == due) {  // +1000: nobody else looks while this one does
            Look();
            InterlockedExchange64(&next, now + 100);
        }
        return free != 0;
    }
};

// One kind of wait. When fewer than one check in eight ends the wait, the checks rest for a while: they would only cost power.
struct Spin {
    volatile LONG tried = 0, hit = 0, rest = 0;
    volatile LONG64 tries = 0, hits = 0;
    template <class Done>
    bool Try(int64_t budget, Done done) {
        if (budget <= 0) return false;
        if (rest > 0) { InterlockedDecrement(&rest); return false; }
        InterlockedIncrement64(&tries);
        const uint64_t t0 = __rdtsc();
        bool ok = false;
        for (;;) {
            for (int i = 0; i < 8; ++i) _mm_pause();
            if (done()) { ok = true; break; }
            if ((int64_t)(__rdtsc() - t0) >= budget) break;
        }
        if (ok) { InterlockedIncrement(&hit); InterlockedIncrement64(&hits); }
        if (InterlockedIncrement(&tried) >= 64) {  // two threads may both land here: a round is judged a little early, nothing more
            if (InterlockedExchange(&hit, 0) < 8) InterlockedExchange(&rest, 512);
            InterlockedExchange(&tried, 0);
        }
        return ok;
    }
};

inline Gate gate;
inline volatile LONG64 budget = 0;  // time stamp ticks, 0 = off: every wait as before
inline Spin spinMw, spinAw;

// rdtsc ticks per microsecond, 0 = no usable clock (then nothing spins)
inline double TscPerUs() {
    LARGE_INTEGER f, a, b;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&a);
    const uint64_t t0 = __rdtsc();
    do { _mm_pause(); QueryPerformanceCounter(&b); } while (b.QuadPart - a.QuadPart < f.QuadPart / 1000);
    const double us = (double)(b.QuadPart - a.QuadPart) * 1e6 / (double)f.QuadPart;
    const double r = (double)(__rdtsc() - t0) / us;
    return r >= 100.0 && r <= 10000.0 ? r : 0.0;
}

// Set once per start (kidswaits.cpp): the PC, then - when somebody switched a check on - whether it may spin at all.
struct Pc { int phys = 0, few = 4, logical = 0, own = 0; bool wine = false; };
inline Pc pc;
inline volatile LONG decided = 0;
inline volatile LONG autoGate = 0;  // jobwakes.cpp: WG_Auto also asks for a free processor
inline const char* WhyNot(const Pc& p, bool integrated) {
    if (p.wine) return "Proton / Wine";
    if (p.phys <= p.few) return "few cores";
    if (integrated) return "integrated graphics card, shared power";
    return nullptr;
}

}  // namespace waitspin
