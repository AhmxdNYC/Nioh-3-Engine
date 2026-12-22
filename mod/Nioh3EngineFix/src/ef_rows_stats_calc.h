// ef_rows_stats_calc.h - the live numbers under Engine Fix's pages, the pure part: counters -> rates over a window -> the two text lines.
// Tests: tests/ef_rows_calc_test.cpp. Live part: ef_rows_stats.cpp.
#pragma once
#include <cstdint>
#include <cstdio>

namespace efrows {

struct Counters {  // as the fixes count them; the 32-bit ones wrap
    long w3 = 0, l1 = 0, fg = 0, w6 = 0, gf = 0, ds = 0;
    uint32_t wkKept = 0, wkSkipped = 0, ppSkipped = 0, m1 = 0, x1 = 0;
    uint64_t fpcHits = 0, fpcMisses = 0, e1 = 0;
    long long w6Ticks = 0, gfTicks = 0, wg = 0;
};
struct Rates {  // per second
    bool known = false;  // a whole window was measured
    double w3 = 0, l1 = 0, fg = 0, wkKept = 0, wkSkipped = 0;
    double w6 = 0, w6Us = 0, gf = 0, gfUs = 0, pp = 0, fpcPct = -1, m1 = 0, x1 = 0, e1 = 0, wg = 0, ds = 0;
};

// b counted `seconds` after a; qpf = QueryPerformanceFrequency (the tick counters).
inline Rates RatesOf(const Counters& a, const Counters& b, double seconds, double qpf) {
    const auto wrap = [&](uint32_t x, uint32_t y) { return (double)(uint32_t)(y - x) / seconds; };
    const auto us = [&](long n0, long n1, long long t0, long long t1) { return n1 > n0 ? (double)(t1 - t0) * 1e6 / qpf / (double)(n1 - n0) : 0.0; };
    Rates r;
    r.known = true;
    r.w3 = (double)(b.w3 - a.w3) / seconds;
    r.l1 = (double)(b.l1 - a.l1) / seconds;
    r.fg = (double)(b.fg - a.fg) / seconds;
    r.wkKept = wrap(a.wkKept, b.wkKept);
    r.wkSkipped = wrap(a.wkSkipped, b.wkSkipped);
    r.w6 = (double)(b.w6 - a.w6) / seconds;
    r.w6Us = us(a.w6, b.w6, a.w6Ticks, b.w6Ticks);
    r.gf = (double)(b.gf - a.gf) / seconds;
    r.gfUs = us(a.gf, b.gf, a.gfTicks, b.gfTicks);
    r.pp = wrap(a.ppSkipped, b.ppSkipped);
    const uint64_t hits = b.fpcHits - a.fpcHits, all = hits + (b.fpcMisses - a.fpcMisses);
    r.fpcPct = all ? 100.0 * (double)hits / (double)all : -1;
    r.m1 = wrap(a.m1, b.m1);
    r.x1 = wrap(a.x1, b.x1);
    r.e1 = (double)(b.e1 - a.e1) / seconds;
    r.wg = (double)(b.wg - a.wg) / seconds;
    r.ds = (double)(b.ds - a.ds) / seconds;
    return r;
}

inline void StatsText(const Rates& r, char* out, size_t cap) {
    if (!r.known) std::snprintf(out, cap, "Stats/s: measuring...");
    else std::snprintf(out, cap, "Stats/s: W3 %.0f  L1 %.0f  F1 %.0f  WK kept %.0f skipped %.0f", r.w3, r.l1, r.fg, r.wkKept, r.wkSkipped);
}
// the experimental switches
inline void ExpStatsText(const Rates& r, char* out, size_t cap) {
    char fpc[16] = "-";
    if (r.fpcPct >= 0) std::snprintf(fpc, sizeof fpc, "%.0f%%", r.fpcPct);
    std::snprintf(out, cap, "Exp/s: W6 %.0f x %.0fus  GF %.0f x %.0fus  PP skip %.0f  FPC hit %s  M1 %.0f  X1 %.0f  E1 %.0f  WG skip %.0f  DS %.0f", r.w6, r.w6Us,
                  r.gf, r.gfUs, r.pp, fpc, r.m1, r.x1, r.e1, r.wg, r.ds);
}

}  // namespace efrows
