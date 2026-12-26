// bossrush_style_calc.h - the Boss Rush end card's Style line: ONE final style score and ONE rank for the whole run, from the Style
// Meter's own fight results and its own grading rules, both from its Core service
// "stylemeter" (../shared/abi/stylemeter_abi.h; glue: bossrush_style.h). Not Training: the meter keeps its results itself,
// Training on or off. Pure: tests/rush_style_test.cpp.
//
//   the run starts        -> StyleRunStart: the meter's newest fight seq is the baseline (older fights are not this run's)
//   every tick of the run -> StyleRunTick: the meter being off, or not rating, at any moment is remembered
//   the end card is up    -> StyleLine
//
// The run's fights = the meter's rated fights after the baseline (each one = one result card: a boss, a duo, a boss and its 2nd form).
// Final style score = max(0, round(sum of every fight's final points)), the points on page 2 of each card (all earned - all lost).
//   A sum, not a mean: each fight adds what it earned, so a 20 s fight adds about a tenth of a 3 min one; short fights cannot dominate.
// Rank = the meter's own grade (style_result.h SrGradeTime, the same code that grades each card, with the player's [StyleMeter]
//   Result* settings) applied to the run as if it were one long fight, so every fight counts by its length:
//     time at each rank   = sum over fights of the card's time at that rank (ms)
//     run length          = sum of the fights' lengths (ms; the time between fights, travel and loads are not fight time)
//     area (HoldPct 0)    = sum of (fight's time average x its length)
//     hit penalty         = time-weighted mean of the fights' own penalties = sum(penalty_i x ms_i) / sum(ms_i)
//     hits for the cap    = time-weighted mean hits per fight, rounded = round(sum(hits_i x ms_i) / sum(ms_i))
//   (penalty and cap per fight, not the run's total hits: the meter's thresholds are per fight; 2 hits over a 10 boss run must not cap
//   the run at A). Then the meter's hold shares, hit cap and S-time rule (ResultSMinSec, on the run's total time at S or higher).
// Deaths: a death ends a Boss Rush; the meter drops the fight the player died in (no card), so it adds no points and no time. Hits
//   taken in the rated fights already cost points and rank through the meter's own rules; nothing extra is taken off.
// A run that did not clear (Defeated, or Ended: quit / a boss could not be summoned) shows the score so far, marked "not cleared".
// Unrated fights (a cleared boss with no result card: the meter dropped it) add nothing; the line says "N of M fights rated".
// Never stale or partial: a meter that was off or not rating at any moment of the run says so instead of a score; while the last
// fight's result is still coming (the meter's ResultEndDelayMs after the last kill) the line says "rating"; no Style Meter = no line.
#pragma once
#include <cstdint>
#include <cstdio>
#include "../../shared/abi/stylemeter_abi.h"

namespace brush {

constexpr uint64_t kStyleGraceMs = 2500;  // after the meter's own end delay: the last result is in by then, or it is not coming
inline const char* StyleRankName(int g) { static const char* const n[7] = {"D", "C", "B", "A", "S", "SS", "SSS"}; return n[g < 0 ? 0 : g > 6 ? 6 : g]; }

struct StyleRun {
    bool armed = false;       // the Style Meter (with the fight log) was there at the run's start: base is good
    uint32_t base = 0;        // its newest fight seq then
    bool offSeen = false;     // it was off at some moment of the run
    bool noRateSeen = false;  // it was on but not rating boss fights at some moment of the run
};
// log = the meter's state now (nullptr = no Style Meter, or one without the fight log)
inline void StyleRunStart(StyleRun& s, const N3SmFightLog* log) {
    s = StyleRun{};
    if (!log) return;
    s.armed = true;
    s.base = log->lastSeq;
    s.offSeen = !log->on;
    s.noRateSeen = log->on && !log->rating;
}
inline void StyleRunTick(StyleRun& s, const N3SmFightLog* log) {
    if (!s.armed || !log) return;  // a meter that vanished mid-run: StyleLine hides the line (log == nullptr then too)
    if (!log->on) s.offSeen = true;
    else if (!log->rating) s.noRateSeen = true;
}

// the run's fights summed (the formula above)
struct StyleTotals {
    int n = 0;                 // rated fights
    double pts = 0;            // sum of final points
    double ms = 0;             // sum of fight lengths
    double atRank[7] = {};     // sum of time at each rank
    double area = 0;           // sum of time average x length
    double penMs = 0, hitsMs = 0, pen = 0, hits = 0;  // time-weighted and plain sums of penalty / hits
};
inline StyleTotals StyleSum(const N3SmFightLog& log, uint32_t base) {
    StyleTotals t;
    const int n = log.n < 0 ? 0 : log.n > N3SMFIGHTLOG_MAX ? N3SMFIGHTLOG_MAX : log.n;
    for (int i = 0; i < n; ++i) {
        const N3SmFight& f = log.f[i];
        if (f.seq <= base) continue;
        const double ms = (double)f.ms;
        ++t.n;
        t.pts += f.pts == f.pts ? (double)f.pts : 0.0;
        t.ms += ms;
        for (int r = 0; r < 7; ++r) t.atRank[r] += (double)f.atRankMs[r];
        t.area += (f.rawAvg > 0.f ? (double)f.rawAvg : 0.0) * ms;
        const double pen = f.penalty > 0.f ? (double)f.penalty : 0.0;
        t.penMs += pen * ms; t.hitsMs += (double)f.hits * ms; t.pen += pen; t.hits += (double)f.hits;
    }
    return t;
}
inline long long StyleScore(const StyleTotals& t) { return t.pts > 0 ? (long long)(t.pts + 0.5) : 0; }
// what the meter's grader gets: the run as one long fight. No fight time at all (one-shot kills only): plain means.
inline N3SmRunGradeIn StyleGradeIn(const StyleTotals& t) {
    N3SmRunGradeIn g{};
    for (int r = 0; r < 7; ++r) g.atRankMs[r] = t.atRank[r];
    g.ms = t.ms; g.area = t.area;
    const double pen = t.ms > 0 ? t.penMs / t.ms : t.n ? t.pen / t.n : 0.0;
    const double hits = t.ms > 0 ? t.hitsMs / t.ms : t.n ? t.hits / t.n : 0.0;
    g.penalty = (float)pen;
    g.capHits = (uint32_t)(hits + 0.5);
    return g;
}
// 12345 -> "12,345"
inline void StyleThousands(long long v, char* out, size_t cap) {
    char d[32]; const int n = snprintf(d, sizeof d, "%lld", v < 0 ? 0 : v);
    size_t o = 0;
    for (int i = 0; i < n && o + 1 < cap; ++i) {
        if (i && (n - i) % 3 == 0 && o + 2 < cap) out[o++] = ',';
        out[o++] = d[i];
    }
    if (cap) out[o < cap ? o : cap - 1] = 0;
}
// the card's line once the run is over. cleared = bosses the run cleared; runCleared = the run's outcome is Cleared; sinceEndMs = ms
// since the run ended; grade = the meter's grade_run (nullptr = no line, like no log).
inline void StyleLine(const StyleRun& s, const N3SmFightLog* log, N3SmGradeRunFn grade, int cleared, bool runCleared, uint64_t sinceEndMs, char* out, size_t cap) {
    if (!out || !cap) return;
    out[0] = 0;
    if (!s.armed || !log || !grade) return;  // no Style Meter at the start or now: no line
    if (s.offSeen || !log->on) { snprintf(out, cap, "Style Meter was off: no final style score"); return; }
    if (s.noRateSeen || !log->rating) { snprintf(out, cap, "No final style score (Style Meter did not rate the fights)"); return; }
    const StyleTotals t = StyleSum(*log, s.base);
    if (!t.n && cleared <= 0 && !runCleared) return;  // beaten by the first boss: the meter drops that fight, there is nothing to rate
    const uint64_t wait = (uint64_t)(log->endDelayMs > 0 ? log->endDelayMs : 0) + kStyleGraceMs;
    if ((log->fightOn || t.n < cleared) && sinceEndMs < wait) { snprintf(out, cap, "Final style score: rating the last fight..."); return; }
    const char* nc = runCleared ? "" : "   \xC2\xB7   not cleared";
    if (!t.n) { snprintf(out, cap, "Final style score: no fight rated%s", nc); return; }
    const N3SmRunGradeIn in = StyleGradeIn(t);
    N3SmRunGradeOut g{};
    if (!grade(&in, &g)) { out[0] = 0; return; }
    char sc[32]; StyleThousands(StyleScore(t), sc, sizeof sc);
    int k = snprintf(out, cap, "Final style score %s   \xC2\xB7   Rank %s%s", sc, StyleRankName(g.grade), nc);
    if (t.n < cleared && k > 0 && (size_t)k < cap) snprintf(out + k, cap - (size_t)k, "   \xC2\xB7   %d of %d fights rated", t.n, cleared);
}

}  // namespace brush
