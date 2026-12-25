#pragma once
// gpu_busy_calc.h - "is the graphics card the limit?", decided from the share of the time the card really worked for the game
// (gpu_busy.h). For the performance reports. Pure: tested by mod/diagnostics/tests/gpu_busy_test.cpp.
//
// Why not from the time the game waits: on 3.00.02 the two waits the mods can see (W6, GF) were 0.2 - 2.8 % of the time while the
// card was busy 95 - 100 % of every frame. A long wait still proves something, a short one proves nothing.
//
// Measured on the main PC, 2026-12-23 (PresentMon, 17 s windows): card at its limit 0.94 - 1.00, effects lowered 0.81 - 0.84. The own
// measurement read 0.01 - 0.04 more than timestamps in a test program, so in doubt it says "not clear" sooner than "not the card".
#include <algorithm>
#include <cmath>
namespace gpubusy {
constexpr double kCard = 0.93;       // from here on the card is the limit
constexpr double kProcessor = 0.87;  // up to here it is not; between the two: not clear
constexpr double kWaits = 0.25;      // no reading of the card: the game waiting this much for the card proves it as well
constexpr double kFewWaits = 0.10;

enum class Limit { Unknown, Card, Unclear, NotCard };
// busy = share of the time, 0..1; below 0 = not measured
inline Limit Judge(double busy) {
    if (!(busy >= 0)) return Limit::Unknown;
    return busy >= kCard ? Limit::Card : busy <= kProcessor ? Limit::NotCard : Limit::Unclear;
}

// Two counters that only grow: how often the card was looked at, and how often it was busy.
struct Reading {
    unsigned long long busy = 0, watched = 0;
};
// The share between two readings, -1 = too few looks to say anything.
inline double Share(const Reading& a, const Reading& b, unsigned atLeast) {
    if (b.watched < a.watched + atLeast || b.busy < a.busy) return -1;
    return (double)(b.busy - a.busy) / (double)(b.watched - a.watched);
}

// How long does an idle card of this computer need for a fence? The shortest time of the last minutes tells: a fence that also waits for
// work only takes longer. RX 9070: shortest 4 us, half of them under 8, 95 % under 30. So "at once" is up to 8 times the shortest, at
// least 60 us. When not one was done within 100 us, an idle card and a busy one look the same: then only Sure (below) may count.
constexpr double kAtOnceUs = 60, kAtOnceMostUs = 300, kFloorMostUs = 100;
constexpr double kFloorSeconds = 150;  // two parts of this length: a time counts for 2.5 to 5 minutes
struct AtOnce {
    double now = 1e9, before = 1e9, since = -1;
    void Add(double us, double sec) {  // us < 0 = this look did not see it done
        if (since < 0) since = sec;
        if (sec - since >= kFloorSeconds) {
            before = sec - since < 2 * kFloorSeconds ? now : 1e9;
            now = 1e9, since = sec;
        }
        if (us >= 0) now = (std::min)(now, us);
    }
    double Floor() const { return (std::min)(now, before); }
    bool Known() const { return Floor() <= kFloorMostUs; }
    double Limit() const { return (std::clamp)(8 * Floor(), kAtOnceUs, kAtOnceMostUs); }  // not known yet: the longest look
};

// A card that never has a gap gives no short answer to learn from (main PC, 23 December: none in the first 62 s of a heavy fight, with the
// next frame always waiting before the last was done). But a fence still waiting after kSureMs waits for work: no idle card needs that long.
// So while "at once" is not known, looks count when nearly all of the last kSureLooks were that late. All others count as "not busy", so
// the share comes out too low, never too high, and less than that proves nothing.
constexpr double kSureMs = 2;
constexpr int kSureLooks = 50;
struct Sure {
    bool late[kSureLooks] = {};
    int looks = 0, hits = 0, at = 0;
    bool Add(bool isLate) {  // true = this look may be counted
        hits += (int)isLate - (int)late[at];
        late[at] = isLate;
        at = (at + 1) % kSureLooks;
        looks = (std::min)(looks + 1, kSureLooks);
        return looks == kSureLooks && hits >= kCard * kSureLooks;
    }
};

// One look: put a signal into the queue, see how long it takes. Windows can stop this thread between any two lines, also inside the call
// that sends the signal, so every time is taken on the safe side: "done after" counts from before the call, "still waiting after" from
// behind it and to before the look. A stopped thread can then make an answer look longer, never shorter. A look that a stop leaves without
// an answer is dropped, and so is one with an answer after a stop that long: the busy ones alone would survive it and the share be too high.
// Io: Us() clock, Signal() false = failed, Done(), Spin() a moment, Wait(us) about that long.
struct Seen {
    bool counts = false;  // false = dropped
    double us = -1;       // done after at most this; below 0 = not seen done
    bool late = false;    // proven to wait longer than kSureMs
};
template <class Io>
Seen LookOnce(Io& io, double longest, bool known, double wakeUs) {  // wakeUs = how much too late Wait may end
    constexpr double kSure = kSureMs * 1000;
    const double t0 = io.Us();
    if (!io.Signal()) return {};
    const double t1 = io.Us();
    double before, after;
    for (;;) {
        before = io.Us();
        const bool done = io.Done();
        after = io.Us();
        if (done) return {after - t0 <= (known ? longest : kSure), after - t0, false};
        if (before - t1 >= longest) break;
        io.Spin();
    }
    if (known) return {t1 - t0 <= longest && before - t1 <= 2 * longest, -1, false};
    while ((before = io.Us()) - t1 < kSure) io.Wait(kSure - (before - t1));
    const bool done = io.Done();
    after = io.Us();
    return {after - t0 < kSure + wakeUs, done ? after - t0 : -1, !done};
}
}  // namespace gpubusy
