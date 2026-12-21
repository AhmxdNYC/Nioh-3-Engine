// assetlog_world_calc.h - where asset create time goes, in loading screens vs in the world (GH #297), and the stage-ready latch of the
// LOADTIME table. Pure: no Windows, no game code (tests/assetlog_test.cpp).
//
// Why: LOADTIME only measures the 58A loading-screen window, and the Create hook only knew each create's wall time. A model that
// pops in late in the world was invisible: "avg 1.66 ms" cannot tell a create that ran from one whose loader thread sat waiting.
// Each create now also has its thread's on-CPU time (QueryThreadCycleTime around the game's call, cycles -> us by a TSC/QPC
// calibration). wall - on-CPU = the time the loader thread was off the CPU inside the create: preempted by other threads (CPU
// starved) or blocked (disk, locks). Together with the world's read rate and hard faults this says which one it was.
// MEASUREMENT ONLY.
#pragma once
#include <cstdint>
#include <cstdio>

namespace assetlog {

// A create counts as "waited" when it took >= kWaitMinMs wall time and at least half of it was off the CPU.
constexpr uint32_t kWaitMinMs = 20;

// Plain totals of one bucket (loading screens / world). assetlog.cpp keeps atomics and copies them into this for the text.
struct CreateAcc {
    uint64_t n = 0;       // creates timed with an on-CPU split
    uint64_t wallUs = 0;  // their wall time on the loader thread
    uint64_t runUs = 0;   // of it on the CPU (thread cycle count)
    uint64_t ge20 = 0;    // creates >= kWaitMinMs wall
    uint64_t waited = 0;  // of those, mostly off the CPU
    uint32_t maxWallMs = 0;
};

// Thread cycles -> us. cyclesPerUs <= 0 (not calibrated) -> 0.
inline uint64_t CyclesToUs(uint64_t cycles, double cyclesPerUs) {
    if (!(cyclesPerUs > 0.0)) return 0;
    return (uint64_t)((double)cycles / cyclesPerUs);
}
// TSC cycles per us from two (rdtsc, qpc) samples; 0 when the interval is too short or the numbers make no sense.
inline double CalibrateCyclesPerUs(uint64_t tsc0, uint64_t tsc1, uint64_t qpc0, uint64_t qpc1, uint64_t qpcFreq) {
    if (tsc1 <= tsc0 || qpc1 <= qpc0 || !qpcFreq) return 0.0;
    const double us = (double)(qpc1 - qpc0) * 1e6 / (double)qpcFreq;
    if (us < 50000.0) return 0.0;  // under 50 ms: too noisy
    const double c = (double)(tsc1 - tsc0) / us;
    return c >= 100.0 && c <= 10000.0 ? c : 0.0;  // 0.1 .. 10 GHz
}
// One create: on-CPU is clamped to the wall time (cycle counts and QPC are separate clocks).
inline uint64_t ClampRun(uint64_t wallUs, uint64_t runUs) { return runUs > wallUs ? wallUs : runUs; }
inline bool IsWaited(uint64_t wallUs, uint64_t runUs) {
    runUs = ClampRun(wallUs, runUs);
    return wallUs >= (uint64_t)kWaitMinMs * 1000 && (wallUs - runUs) * 2 >= wallUs;
}
inline void AddCreate(CreateAcc& a, uint64_t wallUs, uint64_t runUs) {
    runUs = ClampRun(wallUs, runUs);
    ++a.n;
    a.wallUs += wallUs;
    a.runUs += runUs;
    if (wallUs >= (uint64_t)kWaitMinMs * 1000) {
        ++a.ge20;
        if (IsWaited(wallUs, runUs)) ++a.waited;
    }
    const uint64_t ms = wallUs / 1000;
    if (ms > a.maxWallMs) a.maxWallMs = (uint32_t)(ms > 0xFFFFFFFFu ? 0xFFFFFFFFu : ms);
}
inline CreateAcc Minus(const CreateAcc& b, const CreateAcc& a) {  // b - a (b newer); maxWallMs is b's (session max)
    CreateAcc d;
    d.n = b.n - a.n;
    d.wallUs = b.wallUs - a.wallUs;
    d.runUs = b.runUs - a.runUs;
    d.ge20 = b.ge20 - a.ge20;
    d.waited = b.waited - a.waited;
    d.maxWallMs = b.maxWallMs;
    return d;
}
// Share of the create wall time spent off the CPU, 0..100; -1 = nothing timed.
inline int OffPct(const CreateAcc& a) {
    if (!a.wallUs) return -1;
    const uint64_t off = a.wallUs - (a.runUs > a.wallUs ? a.wallUs : a.runUs);
    return (int)((off * 100 + a.wallUs / 2) / a.wallUs);
}

// Process totals of one bucket, added by the 50 ms poller (time, disk reads, process CPU).
struct ProcAcc {
    double s = 0;       // wall seconds in this bucket
    double readMb = 0;  // GetProcessIoCounters ReadTransferCount delta
    double cpuS = 0;    // process kernel + user seconds
};

// One text line: "<label>: N creates, wall X s, on-CPU Y s (Z% off-CPU), >= 20 ms: a (b mostly off-CPU), longest c ms"
inline int CreateLine(char* out, size_t cap, const char* label, const CreateAcc& a) {
    if (!a.n) return snprintf(out, cap, "%s: no creates timed\r\n", label);
    const int off = OffPct(a);
    return snprintf(out, cap, "%s: %llu creates, wall %.1f s, on-CPU %.1f s (%d%% off-CPU), >= %u ms: %llu (%llu mostly off-CPU), longest %u ms\r\n",
                    label, (unsigned long long)a.n, (double)a.wallUs / 1e6, (double)a.runUs / 1e6, off < 0 ? 0 : off, (unsigned)kWaitMinMs,
                    (unsigned long long)a.ge20, (unsigned long long)a.waited, a.maxWallMs);
}
inline int ProcLine(char* out, size_t cap, const char* label, const ProcAcc& p) {
    if (p.s < 1.0) return snprintf(out, cap, "%s: under 1 s so far\r\n", label);
    return snprintf(out, cap, "%s: %.0f s, read %.1f MB/s, process CPU %.2f cores\r\n", label, p.s, p.readMb / p.s, p.cpuS / p.s);
}
// What the world bucket says, in one line. Needs >= 200 timed world creates; else says so.
inline const char* WorldVerdict(const CreateAcc& w) {
    if (w.n < 200) return "too few creates outside loading screens to say";
    const int off = OffPct(w);
    if (off >= 50) return "world creates spent most of their time OFF the CPU: the loader threads waited (preempted by other threads = CPU starved, or blocked on disk / locks; check the read rate and hard faults)";
    if (off >= 25) return "world creates were partly off the CPU: some waiting (CPU contention or disk), mostly the create work itself";
    return "world creates spent most of their time ON the CPU: the create work itself is the cost, not waiting";
}

// LOADTIME set->ready. The stage state ([45B9E58]+760h) can still be 3 (ready) from the previous stage when the 58A flag rises;
// latching on the first 3 then gave "set->ready 0.0" on every load after the first (GH #297 report: loads #2..#9). The latch now
// needs the state to leave 3 during this load first; a load where it never left 3 has no split ("-").
struct ReadyLatch {
    bool sawNotReady = false;
    bool done = false;
};
// One poll: readOk = the state was read. Returns true on the poll that latches "ready".
inline bool ReadyStep(ReadyLatch& l, bool readOk, int state) {
    if (l.done || !readOk) return false;
    if (state != 3) {
        l.sawNotReady = true;
        return false;
    }
    if (!l.sawNotReady) return false;
    l.done = true;
    return true;
}

// Rolling window over cumulative snapshots pushed every 10 s: Delta() = newest - the one N pushes ago (or the oldest kept).
template <class T, int N>
struct SnapRing {
    T s[N + 1];
    int count = 0;  // pushes so far
    void Push(const T& v) {
        s[count % (N + 1)] = v;
        ++count;
    }
    bool Ready() const { return count >= 2; }
    const T& Newest() const { return s[(count - 1) % (N + 1)]; }
    const T& Base() const { return count > N ? s[(count - 1 - N) % (N + 1)] : s[0]; }
    int Span() const { return count > N ? N : count - 1; }  // pushes covered
};

// Everything the "where create time went" text needs (assetlog.cpp fills it from its atomics / poller totals).
struct WorldInput {
    double cyclesPerUs = 0;  // 0 = TSC calibration failed: no on-CPU split
    CreateAcc load, world;   // session, by bucket
    bool haveProc = false;   // the poller totals were readable (crash path: lock busy -> false)
    ProcAcc procLoad, procWorld;
    bool haveWin = false;  // a 60 s (or shorter, early) world window
    CreateAcc winC;
    ProcAcc winP;
};
// The text block at the top of "-- asset loading --". Returns chars written.
inline size_t WorldSectionText(char* out, size_t cap, const WorldInput& in) {
    if (!cap) return 0;
    size_t n = 0;
    auto put = [&](int k) {
        if (k > 0) n += (size_t)k;
        if (n >= cap) n = cap - 1;
    };
    put(snprintf(out + n, cap - n, "  where create time went (GH #297; wall time of each create on the loader thread, on-CPU from the thread's cycle count; "
                                   "off-CPU = preempted or blocked):\r\n"));
    if (!(in.cyclesPerUs > 0.0)) {
        put(snprintf(out + n, cap - n, "    (no on-CPU split: TSC calibration failed)\r\n"));
        return n;
    }
    put(CreateLine(out + n, cap - n, "    in loading screens", in.load));
    put(CreateLine(out + n, cap - n, "    in the world      ", in.world));
    if (in.haveWin) put(CreateLine(out + n, cap - n, "    world, last 60 s  ", in.winC));
    if (in.haveProc) {
        put(ProcLine(out + n, cap - n, "    world time        ", in.procWorld));
        if (in.haveWin) put(ProcLine(out + n, cap - n, "    world, last 60 s  ", in.winP));
        put(ProcLine(out + n, cap - n, "    loading screens   ", in.procLoad));
    }
    put(snprintf(out + n, cap - n, "    -> %s\r\n", WorldVerdict(in.world)));
    return n;
}

}  // namespace assetlog
