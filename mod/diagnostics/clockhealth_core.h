// clockhealth_core.h - CLOCK log core (#166315, human #166313): per-frame clock/pacing accumulator, no Windows calls,
// so tests\clockhealth_test.cpp can feed it synthetic frame times.
//
// Fed from hitchlog::OnGamePresent (game presenting thread, every frame) with the QPC delta since the previous game
// present, plus the Training boss state. Every 30 s hitchlog writes one 'CLOCK 30s' line from Take(); the startup
// 'CLOCK start' line (QPC frequency, timer resolution, invariant TSC, OS build, HAGS, power plan) is in hitchlog.cpp.
// Purpose: a player whose game logic misbehaves above 60 fps (summoned boss Ki refill stall, report #193) - does his
// PC's clock or frame pacing look different from ours? Flags name the signal so a report proves it.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace clockhealth {

struct Window {
    uint64_t frames = 0;        // game presents with a dt in this window
    uint64_t nonPos = 0;        // dt <= 0: QPC did not move forward between two presents (clock fault)
    uint64_t jumps = 0;         // dt > 4x the window's running mean and > 50 ms (time jump / stall)
    uint64_t over60 = 0;        // frames faster than 60 fps (dt < 16.4 ms)
    uint64_t bossFrames = 0;    // frames while Training says a summoned boss is alive
    uint64_t bossOver60 = 0;    // of those, faster than 60 fps
    double sumMs = 0, sumSqMs = 0, minMs = 1e300, maxMs = 0;
    // QPC vs unbiased interrupt time over the window (two independent Windows time sources)
    int64_t qpc0 = 0, qpc1 = 0;      // QPC ticks at the window start / end
    uint64_t it0 = 0, it1 = 0;       // 100 ns interrupt time at the window start / end
};

class Acc {
public:
    void Begin(int64_t qpc, uint64_t interrupt100ns) {
        w_ = Window{};
        w_.qpc0 = w_.qpc1 = qpc;
        w_.it0 = w_.it1 = interrupt100ns;
    }
    // dtTicks = QPC delta between two game presents on the same thread; boss = a summoned boss is alive
    void Add(int64_t dtTicks, int64_t freq, bool boss) {
        if (freq <= 0) return;
        ++w_.frames;
        if (dtTicks <= 0) {
            ++w_.nonPos;
            return;
        }
        const double ms = (double)dtTicks * 1000.0 / (double)freq;
        const uint64_t pos = w_.frames - 1 - w_.nonPos;  // earlier frames with a positive dt
        const double mean = pos ? w_.sumMs / (double)pos : ms;
        if (pos >= 8 && ms > 50.0 && ms > 4.0 * mean) ++w_.jumps;
        w_.sumMs += ms;
        w_.sumSqMs += ms * ms;
        if (ms < w_.minMs) w_.minMs = ms;
        if (ms > w_.maxMs) w_.maxMs = ms;
        const bool fast = ms < 16.4;
        if (fast) ++w_.over60;
        if (boss) {
            ++w_.bossFrames;
            if (fast) ++w_.bossOver60;
        }
    }
    void End(int64_t qpc, uint64_t interrupt100ns) {
        w_.qpc1 = qpc;
        w_.it1 = interrupt100ns;
    }
    const Window& Get() const { return w_; }

private:
    Window w_;
};

struct Summary {
    double fps = 0, meanMs = 0, sdMs = 0, minMs = 0, maxMs = 0, cv = 0;  // cv = sd / mean (pacing jitter)
    double over60Pct = 0, bossOver60Pct = 0, bossSec = 0;
    double driftPpm = 0;  // (QPC elapsed - interrupt time elapsed) / interrupt time elapsed; 0 when unknown
    bool driftKnown = false;
};

inline Summary Summarize(const Window& w, int64_t freq) {
    Summary s;
    const uint64_t n = w.frames - w.nonPos;
    if (n) {
        s.meanMs = w.sumMs / (double)n;
        const double var = w.sumSqMs / (double)n - s.meanMs * s.meanMs;
        s.sdMs = var > 0 ? std::sqrt(var) : 0;
        s.minMs = w.minMs;
        s.maxMs = w.maxMs;
        s.cv = s.meanMs > 0 ? s.sdMs / s.meanMs : 0;
        s.fps = s.meanMs > 0 ? 1000.0 / s.meanMs : 0;
        s.over60Pct = 100.0 * (double)w.over60 / (double)n;
    }
    if (w.bossFrames) s.bossOver60Pct = 100.0 * (double)w.bossOver60 / (double)w.bossFrames;
    s.bossSec = s.meanMs * (double)w.bossFrames / 1000.0;
    if (freq > 0 && w.it1 > w.it0 + 10000000ull && w.qpc1 > w.qpc0) {  // >= 1 s of interrupt time
        const double qSec = (double)(w.qpc1 - w.qpc0) / (double)freq;
        const double iSec = (double)(w.it1 - w.it0) / 1e7;
        s.driftPpm = (qSec - iSec) / iSec * 1e6;
        s.driftKnown = true;
    }
    return s;
}

// flag names for the line (stable: tools grep them). Thresholds: drift 500 ppm (0.05 %), cv 0.5, any dt <= 0,
// any jump. Writes "ok" when none.
inline void Flags(const Window& w, const Summary& s, char* buf, unsigned n) {
    if (!n) return;
    buf[0] = 0;
    unsigned at = 0;
    auto add = [&](const char* f) {
        const int r = std::snprintf(buf + at, n - at, "%s%s", at ? "," : "", f);
        if (r > 0 && at + (unsigned)r < n) at += (unsigned)r;
    };
    if (w.nonPos) add("QPC_STUCK");
    if (s.driftKnown && std::fabs(s.driftPpm) > 500.0) add("DRIFT");
    if (w.jumps) add("JUMP");
    if (s.cv > 0.5) add("JITTER");
    if (w.bossFrames && s.bossOver60Pct > 50.0) add("BOSS_OVER60");
    if (!at) std::snprintf(buf, n, "ok");
}

}  // namespace clockhealth
