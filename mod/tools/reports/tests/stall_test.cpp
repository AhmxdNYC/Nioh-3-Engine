// stall_test.cpp - STALL lines (src/stall_calc.h, GH #291): when a no-frame stretch is logged, and the thread-state text.
#include <cassert>
#include <cstdio>
#include <cstring>

#include "../src/stall_calc.h"

int main() {
    using namespace stall;
    {  // GH #299: a 930 s loading screen with frames flowing: rounds at 60, 90 .. 330 s (10), then the end on the next tick
        LoadWatch lw;
        assert(lw.Tick(0, 0) == 0);
        int got[4] = {};
        for (int s = 0; s <= 930; ++s) ++got[lw.Tick(7, s * 1000)];
        assert(got[1] == 1 && got[2] == kLoadMaxRounds - 1 && got[3] == 0);
        assert(lw.load == 7 && lw.rounds == kLoadMaxRounds && lw.lastAt == 330000 && lw.maxAge == 930000);
        assert(lw.Tick(0, 0) == 3 && lw.endedLoad == 7 && lw.endedRounds == kLoadMaxRounds && lw.endedAge == 930000);
        assert(lw.Tick(0, 0) == 0 && lw.load == 0);
        // a 59 s load: nothing, no end event
        for (int s = 0; s < 60; ++s) assert(lw.Tick(8, s * 1000) == 0);
        assert(lw.Tick(0, 0) == 0);
        // a 75 s load: one round, then the end
        int r1 = 0;
        for (int s = 0; s <= 75; ++s) r1 += lw.Tick(9, s * 1000) == 1;
        assert(r1 == 1 && lw.Tick(0, 0) == 3 && lw.endedLoad == 9 && lw.endedRounds == 1);
        // the next load starts at once (no 0 tick between): the old one ends first, the new one counts from its own age
        for (int s = 0; s <= 61; ++s) lw.Tick(10, s * 1000);
        assert(lw.load == 10 && lw.rounds == 1);
        assert(lw.Tick(11, 2000) == 3 && lw.endedLoad == 10);
        assert(lw.Tick(11, 3000) == 0 && lw.load == 0);
        assert(lw.Tick(11, 60000) == 1 && lw.load == 11);
        // a late first tick (the watcher saw the load only at 200 s): first round right away, then every 30 s
        LoadWatch late;
        assert(late.Tick(3, 200000) == 1 && late.Tick(3, 229000) == 0 && late.Tick(3, 230000) == 2);
    }
    {  // Diagnostics off: EngineFix's own count gives the same rounds
        LoadCount c;
        LoadWatch lw;
        uint32_t no = 9, age = 9;
        int got[4] = {};
        c.Tick(false, 1000, no, age);
        assert(no == 0 && age == 0);
        for (int s = 0; s <= 95; ++s) {
            c.Tick(true, 5000 + s * 1000ull, no, age);
            assert(no == 1 && age == s * 1000u);
            ++got[lw.Tick(no, (int)age)];
        }
        assert(got[1] == 1 && got[2] == 1 && got[3] == 0);
        c.Tick(false, 101000, no, age);
        assert(no == 0 && lw.Tick(no, (int)age) == 3 && lw.endedLoad == 1);
        c.Tick(true, 102000, no, age);
        assert(no == 2 && age == 0);
    }
    {  // report #291: frames start, then 240 s without one; then frames again
        Watch w;
        int got[4] = {};
        for (int s = 0; s < 20; ++s) assert(w.Tick(true, 16, 15000 + s * 1000) == 0);
        for (int s = 1; s <= 240; ++s) ++got[w.Tick(true, s * 1000, 20000 + s * 1000)];
        assert(got[1] == 1 && got[2] == 7 && got[3] == 0);  // at 30 s, then 60, 90 .. 240 s
        assert(w.Tick(true, 12, 262000) == 3 && w.maxAge == 240000);
        assert(w.Tick(true, 12, 263000) == 0 && !w.on);
        // a 29 s stretch is never logged
        for (int s = 1; s <= 29; ++s) assert(w.Tick(true, s * 1000, 300000 + s * 1000) == 0);
        assert(w.Tick(true, 5, 330000) == 0);
        // the cap: 10 rounds, then only the end line
        int rounds = 0;
        for (int s = 1; s <= 1200; ++s) {
            const int r = w.Tick(true, s * 1000, 400000 + s * 1000);
            rounds += r == 1 || r == 2;
        }
        assert(rounds == kMaxLines && w.Tick(true, 3, 1700000) == 3);
    }
    {  // no frame yet: counts from the mod start
        Watch w;
        assert(w.Tick(false, 0, 29000) == 0 && w.Tick(false, 0, 30000) == 1 && w.Tick(false, 0, 45000) == 0 &&
               w.Tick(false, 0, 60000) == 2);
        assert(w.Tick(true, 10, 61000) == 3);
    }
    {
        Thr t[6];
        auto set = [&](int i, unsigned long tid, const char* n, float pct, int st, int wr) {
            t[i].tid = tid;
            snprintf(t[i].name, sizeof t[i].name, "%s", n);
            t[i].pct = pct;
            t[i].state = st;
            t[i].wait = wr;
        };
        set(0, 10100, "[App]Game", 2.0f, 5, 15);
        set(1, 15752, "KIDSTaskScheduler0", 97.0f, 2, -1);
        set(2, 1268, "KIDSTS[s7:RequestLoad]6", 0.0f, 5, 9);
        set(3, 4000, "", 0.0f, 5, 6);
        set(4, 4001, "worker", 30.0f, 1, -1);
        set(5, 4002, "x", 0.0f, -1, -1);
        char b[300];
        const int n = StateLine(b, sizeof b, t, 6);
        assert(n > 0 && strcmp(b, "threads 6: run 1 ready 1 wait 3 unread 1 (UserRequest 1, WrPageIn 1, WrQueue 1)") == 0);
        const int m = BusyLine(b, sizeof b, t, 6, 2, 4);
        assert(m > 0 && (size_t)m < sizeof b);
        assert(strcmp(b, "busiest: KIDSTaskScheduler0(15752) 97% Running, worker(4001) 30% Ready, [App]Game(10100) 2% Wait:WrQueue, "
                         "KIDSTS[s7:RequestLoad]6(1268) 0% Wait:WrPageIn") == 0);
        char small[60];
        BusyLine(small, sizeof small, t, 6, 6, 6);
        assert(strlen(small) < sizeof small && strncmp(small, "busiest: KIDSTaskScheduler0(15752) 97% Running", 46) == 0);
        assert(strcmp(StateName(5), "Wait") == 0 && strcmp(WaitName(9), "WrPageIn") == 0 && strcmp(WaitName(99), "?") == 0);
    }
    printf("stall_test: PASS\n");
    return 0;
}
