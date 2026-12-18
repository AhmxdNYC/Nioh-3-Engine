// clockhealth_test.cpp - CLOCK log core (src/clockhealth_core.h, #166315): synthetic frame streams -> summary + flags.
#undef NDEBUG
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../../overlay/clockhealth_core.h"

using namespace clockhealth;

static const int64_t F = 10000000;  // 10 MHz QPC (the usual Windows value)

static int64_t Ticks(double ms) { return (int64_t)(ms * F / 1000.0 + 0.5); }

int main() {
    char fl[96];
    {  // steady 60 fps, clean clock, no boss -> ok
        Acc a;
        a.Begin(0, 0);
        for (int i = 0; i < 1800; ++i) a.Add(Ticks(16.667), F, false);
        a.End(Ticks(30000), 300000000ull);
        const Summary s = Summarize(a.Get(), F);
        Flags(a.Get(), s, fl, sizeof fl);
        assert(std::fabs(s.fps - 60.0) < 0.1);
        assert(s.over60Pct == 0 && s.cv < 0.01 && s.driftKnown && std::fabs(s.driftPpm) < 1);
        assert(!strcmp(fl, "ok"));
    }
    {  // 120 fps in a boss fight -> BOSS_OVER60 only
        Acc a;
        a.Begin(0, 0);
        for (int i = 0; i < 3600; ++i) a.Add(Ticks(8.333), F, true);
        a.End(Ticks(30000), 300000000ull);
        const Summary s = Summarize(a.Get(), F);
        Flags(a.Get(), s, fl, sizeof fl);
        assert(s.bossOver60Pct > 99 && std::fabs(s.bossSec - 30.0) < 0.1);
        assert(!strcmp(fl, "BOSS_OVER60"));
    }
    {  // faulty clock: QPC stuck twice, one 400 ms jump, QPC runs 0.1 % fast vs interrupt time, uneven pacing
        Acc a;
        a.Begin(0, 0);
        for (int i = 0; i < 1000; ++i) a.Add(Ticks(i % 2 ? 4.0 : 24.0), F, false);
        a.Add(0, F, false);
        a.Add(-5, F, false);
        a.Add(Ticks(400), F, false);
        a.End(Ticks(30030), 300000000ull);  // 30.03 s of QPC in 30 s of interrupt time = +1000 ppm
        const Summary s = Summarize(a.Get(), F);
        Flags(a.Get(), s, fl, sizeof fl);
        assert(a.Get().nonPos == 2 && a.Get().jumps == 1);
        assert(s.driftKnown && std::fabs(s.driftPpm - 1000.0) < 1.0);
        assert(s.cv > 0.5);
        assert(!strcmp(fl, "QPC_STUCK,DRIFT,JUMP,JITTER"));
    }
    {  // no interrupt-time span -> drift unknown, never flagged; empty window -> zeros, ok
        Acc a;
        a.Begin(5, 7);
        const Summary s = Summarize(a.Get(), F);
        Flags(a.Get(), s, fl, sizeof fl);
        assert(!s.driftKnown && s.fps == 0 && !strcmp(fl, "ok"));
    }
    std::printf("clockhealth_test: ALL PASS\n");
    return 0;
}
