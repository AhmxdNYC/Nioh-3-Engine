// test_holdkeygap.cpp - HoldKeyGap window rule (holdkeygap.h WindowStart). Simulates the key scan over uneven frame steps:
// stock [t, t+step) skips a key in the gap, the widened window tests it exactly once; fixed dt is unchanged.
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstring>
#include "../../input/holdkeygap.h"

static int FiresStock(const float* steps, int n, float t0, float key, bool fix) {
    // scan sees (t, s_n); then t += s_{n+1}  (window of this frame uses the step the frame came in with)
    int fired = 0;
    float t = t0, prevEnd = 0, prevT = 0;
    bool same = false;
    for (int i = 0; i < n; ++i) {
        const float s = steps[i];
        float lo = fix ? holdkeygap::WindowStart(same, prevEnd, prevT, t, s) : t;
        if (lo <= key && key < t + s) ++fired;
        same = true; prevEnd = t + s; prevT = t;
        if (i + 1 < n) t += steps[i + 1];
    }
    return fired;
}

// Mode 3 (the shipped fix): the game counts held frames (c) and the stock getter returns c * 60 / setting. Simulate a
// 120 setting running at real fps; return the getter value the fix gives after holdMs of real hold.
static int Mode3Held(float realFps, int setting, float holdMs, int* stockOut) {
    const float d = 1.0f / realFps;
    float held = 0.0f;
    uint32_t last = 0, c = 0;
    for (float t = 0.0f; t + 1e-6f < holdMs / 1000.0f; t += d) {
        ++c;
        held = holdkeygap::NextHeldSec(held, c, last, last ? d : 0.0f, d);
        last = c;
    }
    const int stock = (int)((float)c * 60.0f / (float)setting);
    if (stockOut) *stockOut = stock;
    return holdkeygap::HeldReal(stock, held, c, last);
}

static void TestMode3() {
    int stock = 0;
    // #120730 case: 120 setting, ~90 fps real, 220 ms hold -> stock 9-10 (< 12, MA key fails), fix >= 12 (13 real 1/60 s)
    const int fixed = Mode3Held(90.0f, 120, 220.0f, &stock);
    assert(stock < 12);
    assert(fixed >= 12 && fixed <= 14);
    // setting == real fps: no change
    assert(Mode3Held(60.0f, 60, 220.0f, &stock) == stock);
    assert(Mode3Held(120.0f, 120, 300.0f, &stock) == stock);
    // never below stock
    for (float fps = 30.0f; fps <= 240.0f; fps += 7.0f)
        for (float ms = 20.0f; ms <= 2000.0f; ms += 37.0f) assert(Mode3Held(fps, 120, ms, &stock) >= stock);
    // release / untracked / count went back: stock
    assert(holdkeygap::NextHeldSec(0.5f, 0, 30, 0.01f, 0.01f) == 0.0f);
    assert(holdkeygap::HeldReal(7, 1.0f, 0, 10) == 7);
    assert(holdkeygap::HeldReal(7, 1.0f, 10, 0) == 7);
    assert(holdkeygap::HeldReal(7, 1.0f, 5, 10) == 7);
    // new press re-seeds from the count (c < last): 3 frames at 10 ms EMA
    assert(holdkeygap::NextHeldSec(2.0f, 3, 50, 0.01f, 0.01f) > 0.029f && holdkeygap::NextHeldSec(2.0f, 3, 50, 0.01f, 0.01f) < 0.031f);
    // pause: a 1 s gap is not added. A 200 ms hitch is kept (GH #150). The old count/15 cap turned a hitch into
    // 66.67 ms per counted frame and clipped the hold.
    assert(holdkeygap::NextHeldSec(0.1f, 11, 10, 1.0f, 0.01f) == 0.1f);
    {
        const float h = holdkeygap::NextHeldSec(0.6f, 11, 10, 0.2f, 0.01f);
        assert(h > 0.79f && h < 0.81f);
    }
    // GH #149: 60 setting at 25 / 20 / 16 real fps (CPU-bound lows), 220 ms hold -> stock < 12, fix >= 12. With the old
    // 30 fps cap these stayed at 10-11 (the player's log: frames 5 stock 5 real 10, frame 33.33 ms).
    const float lows[] = {25.0f, 20.0f, 16.0f};
    for (float fps : lows) {
        const int f = Mode3Held(fps, 60, 220.0f, &stock);
        assert(stock < 12);
        assert(f >= 12 && f <= 16);
    }
    // the player's logged frame: 5 counted frames held 200 ms real -> 12, not 10
    assert(holdkeygap::HeldReal(5, holdkeygap::NextHeldSec(0.16f, 5, 4, 0.04f, 0.04f), 5, 4) >= 12);
    // GH #150: counter stuck at 2 across 14 frames at 63 fps (~222 ms). Old cap = 2/15 s -> 8 of the 12 the
    // martial-art key needs. His log was this cap saturating (6 counts -> 24, 66.67 ms).
    {
        float held = 0.0f;
        uint32_t c = 0, last = 0;
        const float d = 1.0f / 63.0f;
        for (int i = 0; i < 14; ++i) {
            if (i == 0) c = 1;
            else if (i == 1) c = 2;
            held = holdkeygap::NextHeldSec(held, c, last, last ? d : 0.0f, d);
            last = c;
        }
        const int r = holdkeygap::HeldReal(1, held, c, last);
        assert(r >= 12);
    }
    // his session: 120 setting, ~63 fps, 220 ms hold. Stock stays under 12; the fix must clear it.
    {
        const int f = Mode3Held(63.0f, 120, 220.0f, &stock);
        assert(stock < 12);
        assert(f >= 12 && f <= 16);
    }
    // 2026-12-04: a 78 ms tap (5 counted frames), then the count freezes at 5 after key-up. The live log had the fix climb to
    // 37 (>= 12 = martial art). With the release seen, the frozen press must stay put however long the getter is asked.
    {
        const float d = 1.0f / 60.0f;
        float held = 0.0f, since = 0.0f;
        uint32_t c = 0, last = 0;
        for (int i = 0; i < 5; ++i) { ++c; held = holdkeygap::NextHeldSec(held, c, last, last ? d : 0.0f, d, false, d); last = c; }
        const float tap = held;
        for (int i = 0; i < 60; ++i) {  // 1 s of frames after the release, count frozen
            since += d;
            held = holdkeygap::NextHeldSec(held, c, last, d, d, true, since);
            assert(holdkeygap::HeldReal(2, held, c, last) < 12);
        }
        assert(held == tap);
        // no release seen (missed edge): the stall still stops adding at 0.25 s
        held = tap; since = 0.0f;
        for (int i = 0; i < 60; ++i) { since += d; held = holdkeygap::NextHeldSec(held, c, last, d, d, false, since); }
        assert(held < tap + 0.26f);
    }
    // GH #150 kept: count stuck at 2 for 14 frames at 63 fps while the key is still down (no release) -> still >= 12
    {
        float held = 0.0f, since = 0.0f;
        uint32_t c = 0, last = 0;
        const float d = 1.0f / 63.0f;
        for (int i = 0; i < 14; ++i) {
            const uint32_t prev = c;
            if (i == 0) c = 1;
            else if (i == 1) c = 2;
            since = (c != prev) ? d : since + d;
            held = holdkeygap::NextHeldSec(held, c, last, last ? d : 0.0f, d, false, since);
            last = c;
        }
        assert(holdkeygap::HeldReal(1, held, c, last) >= 12);
    }
    std::printf("PASS mode 3\n");
}

// GH #147: the tracker table recycles stale slots instead of filling up for the rest of the session.
static void TestTrackers() {
    int64_t t[4] = {100, 200, 300, 400};
    const int64_t stale = 1000;
    assert(holdkeygap::PickTracker(t, 2, 4, 450, stale) == 2);   // free slot first
    assert(holdkeygap::PickTracker(t, 4, 4, 1150, stale) == 0);  // full: 100 and 200 are stale, oldest wins
    assert(holdkeygap::PickTracker(t, 4, 4, 1250, stale) == 0);
    assert(holdkeygap::PickTracker(t, 4, 4, 1050, stale) == -1); // full and all ticked in the last 'stale': none
    int64_t u[4] = {5000, 900, 5000, 5000};
    assert(holdkeygap::PickTracker(u, 4, 4, 5100, stale) == 1);  // only the idle one is taken, busy ones (the player) kept
    // 40 input objects come and go (enemies, loads); a new player object after them still gets a slot
    int64_t ring[32] = {};
    int n = 0;
    for (int obj = 0; obj < 40; ++obj) {
        const int64_t now = 10000 + obj * 3000;
        const int i = holdkeygap::PickTracker(ring, n, 32, now, stale);
        assert(i >= 0);
        if (i == n) ++n;
        ring[i] = now;
    }
    assert(holdkeygap::PickTracker(ring, n, 32, 10000 + 41 * 3000, stale) >= 0);
    std::printf("PASS trackers\n");
}


// GH #154 per-press record: simulate the getter + tick for one press and check the summary fields. Diagnostic only.
static void TestPressRecord() {
    using namespace holdkeygap;
    // 63 fps, 120 setting, 240 ms hold, getter asked every frame
    PressStat p;
    const float d = 1.0f / 63.0f;
    float held = 0.0f;
    uint32_t c = 0, last = 0;
    int frames = 0;
    for (float t = 0.0f; t + 1e-6f < 0.24f; t += d) {
        ++c;
        ++frames;
        if (last) NoteStep(p, d);
        held = NextHeldSec(held, c, last, last ? d : 0.0f, d);
        last = c;
        const int stock = (int)((float)c * 60.0f / 120.0f);
        const int ret = HeldReal(stock, held, c, last);
        assert(ret >= stock);
        NoteCall(p, stock, ret, held, false);
    }
    assert(p.calls == frames && p.stockCalls == 0);
    assert(p.maxStock < kMaHeld && p.maxReal >= kMaHeld);
    assert(p.stockAt < 0.0f && p.fixAt > 0.18f && p.fixAt < 0.22f);  // 12/60 s = 200 ms
    assert(p.maxStep > 0.015f && p.maxStep < 0.017f && p.skipped == 0.0f);
    // a 300 ms pause inside the press is reported as skipped, not as a step
    NoteStep(p, 0.3f);
    assert(p.skipped > 0.29f && p.maxStep < 0.017f);
    // press end detection
    assert(PressEnded(0, 5) && PressEnded(2, 9) && !PressEnded(6, 5) && !PressEnded(0, 0) && !PressEnded(3, 0));
    assert(!PressWorthLog(0.05f) && PressWorthLog(0.24f) && !PressWorthLog(5.0f));
    // the summary fits a report state value (95 chars) with the "inNN " prefix, even with wide numbers
    char buf[160];
    PressStat w;
    w.calls = 999; w.stockCalls = 999; w.maxStock = 999; w.maxReal = 999; w.stockAt = 2.999f; w.fixAt = 2.999f; w.maxStep = 0.249f;
    w.skipped = 0.999f;
    const int n = FormatPress(buf, sizeof buf, 63, 2.999f, 99999u, w, 123456);
    std::printf("press line %d chars: %s\n", n, buf);
    assert(n + 5 <= 95);
    FormatPress(buf, sizeof buf, 2, 0.24f, (uint32_t)frames, p, 240);
    std::printf("press line: %s\n", buf);
    assert(std::strstr(buf, "stk-") != nullptr && std::strstr(buf, " fix") != nullptr && std::strstr(buf, " key240") != nullptr);
    FormatPress(buf, sizeof buf, 2, 0.24f, (uint32_t)frames, p, -1);
    assert(std::strstr(buf, " key-") != nullptr);
    // fps while held = counted frames / real seconds
    assert(PressFps(0.2f, 12) == 60 && PressFps(0.0f, 5) == 0 && PressFps(0.2f, 0) == 0 && PressFps(0.001f, 999) == 999);
    // GH #154 live #127721: the count freezes on key-up instead of going to 0. Held 14 frames, then frozen: the record
    // closes on the kStillEnd-th unchanged tick, once.
    {
        int still = 0;
        uint32_t last = 0;
        int ends = 0, endAt = -1;
        const uint32_t seq[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 14, 14, 14, 14, 14, 14};
        for (int i = 0; i < (int)(sizeof seq / sizeof seq[0]); ++i) {
            if (PressStopped(seq[i], last, still)) { ++ends; endAt = i; }
            last = seq[i];
        }
        assert(ends == 1 && endAt == 13 + kStillEnd);
        // a hitch inside the hold (count jumps by several) does not end it; a 0 count never "stops"
        still = 0;
        assert(!PressStopped(9, 5, still) && !PressStopped(10, 9, still) && still == 0);
        assert(!PressStopped(0, 0, still) && !PressStopped(0, 7, still));
        // two unchanged ticks then a rise: not ended, counter reset
        still = 0;
        assert(!PressStopped(5, 5, still) && !PressStopped(5, 5, still) && !PressStopped(6, 5, still) && still == 0);
    }
    // player match: a device release within kReleaseMatchMs
    assert(IsPlayerPress(true, 40) && IsPlayerPress(true, kReleaseMatchMs) && !IsPlayerPress(true, kReleaseMatchMs + 1));
    assert(!IsPlayerPress(false, 10) && !IsPlayerPress(true, -5));
    // a fallback call (press not tracked yet) is counted
    PressStat f;
    NoteCall(f, 3, 3, 0.0f, true);
    assert(f.calls == 1 && f.stockCalls == 1 && f.fixAt < 0.0f);
}

// human 2026-12-08: native PlayStation pad (no XInput): no release is ever seen and nothing is ever down. A 1-frame tap's
// frozen count must stay a tap (live 1.8.90: "frames 1 stock 1 real 14"). A key the mod sees down still gets the GH #150 stall.
static void TestStallNeedsKeyDown() {
    using holdkeygap::NextHeldSec; using holdkeygap::HeldReal; using holdkeygap::StallKeyUp;
    const float d = 1.0f / 60.0f;
    for (int down = 0; down < 2; ++down) {
        float held = NextHeldSec(0.0f, 1, 0, 0.0f, d);  // new press, count 1
        float since = d;
        for (int f = 0; f < 30; ++f, since += d)
            held = NextHeldSec(held, 1, 1, d, d, StallKeyUp(false, true, down != 0), since);
        const int r = HeldReal(1, held, 1, 1);
        if (down) assert(r >= 12);   // held key, count stalled: real time counts (GH #150)
        else assert(r == 1);         // tap, nothing down: stays 1
    }
    assert(StallKeyUp(true, true, true) && StallKeyUp(true, false, false));
    assert(!StallKeyUp(false, false, false));  // no down info (old builds / no hook): old rule
}

int main() {
    TestStallNeedsKeyDown();
    TestMode3();
    TestPressRecord();
    TestTrackers();
    const float fixed[] = {0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f};
    assert(FiresStock(fixed, 8, 10.0f, 12.0f, false) == 1);
    assert(FiresStock(fixed, 8, 10.0f, 12.0f, true) == 1);
    // 11.82 (step 0.12) -> 12.48 (step 0.66): stock misses 12.0, fix fires once
    const float uneven[] = {0.12f, 0.66f, 0.5f, 0.5f};
    assert(FiresStock(uneven, 4, 11.82f, 12.0f, false) == 0);
    assert(FiresStock(uneven, 4, 11.82f, 12.0f, true) == 1);
    // overlap (big then small): stock may fire twice, fix never narrows (same count as stock)
    const float shrink[] = {0.9f, 0.2f, 0.2f};
    assert(FiresStock(shrink, 3, 11.5f, 12.3f, true) == FiresStock(shrink, 3, 11.5f, 12.3f, false));
    // new move / seek / long jump: stock
    assert(holdkeygap::WindowStart(false, 11.0f, 10.9f, 12.0f, 0.5f) == 12.0f);
    assert(holdkeygap::WindowStart(true, 11.0f, 10.9f, 20.0f, 0.5f) == 20.0f);
    assert(holdkeygap::WindowStart(true, 13.0f, 12.9f, 12.0f, 0.5f) == 12.0f);
    assert(holdkeygap::WindowStart(true, 11.0f, 10.9f, 12.0f, 0.0f) == 12.0f);
    assert(holdkeygap::WindowStart(true, 11.94f, 11.82f, 12.48f, 0.66f) == 11.94f);
    // randomized: with the fix every integer key in range fires at least once for any step sequence
    unsigned r = 12345;
    for (int trial = 0; trial < 2000; ++trial) {
        float steps[64];
        for (int i = 0; i < 64; ++i) { r = r * 1103515245u + 12345u; steps[i] = 0.2f + (float)((r >> 8) % 1000) / 1000.0f; }
        float total = 0; for (int i = 1; i < 64; ++i) total += steps[i];
        for (int k = 1; k < (int)total - 1; ++k) assert(FiresStock(steps, 64, 0.0f, (float)k, true) >= 1);
    }
    std::printf("PASS test_holdkeygap\n");
    return 0;
}
