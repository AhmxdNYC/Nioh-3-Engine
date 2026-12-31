// ef_rows_stats.cpp - the live numbers the menu shows under Engine Fix's pages (N3SectionStatus.line, ef_rows.h): what the fixes did in
// the last second, the GPU state and the GPU profiler's passes.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include "ef_rows.h"
#include "ef_rows_stats_calc.h"

namespace efrows {
namespace {
Rates g_rates[2];  // one is read while the other is written, at most once a second
std::atomic<int> g_now{0};

template <class T>
T Read(volatile T* p) { return p ? *p : T(); }

Counters CountersNow() {
    const RowHost& h = Host();
    Counters c;
    c.w3 = Read(h.w3Count);
    c.l1 = Read(h.l1Count);
    c.fg = Read(h.fgCount);
    c.wkKept = Read(h.wkKept);
    c.wkSkipped = Read(h.wkSkipped);
    c.w6 = Read(h.w6Waits);
    c.w6Ticks = Read(h.w6Ticks);
    c.gf = Read(h.gfWaits);
    c.gfTicks = Read(h.gfTicks);
    c.ppSkipped = Read(h.ppSkipped);
    c.fpcHits = Read(h.fpcHits);
    c.fpcMisses = Read(h.fpcMisses);
    c.m1 = Read(h.m1Refresh);
    c.x1 = Read(h.x1Skip);
    c.e1 = Read(h.e1Skip);
    c.wg = Read(h.wgSkipped);
    c.ds = Read(h.dsWaits);
    return c;
}
void Line(N3SectionStatus& o, uint32_t color, const char* text) {
    if (!text[0] || o.line_n >= N3SECTIONS_STATUS_LINES) return;
    N3SectionLine& l = o.line[o.line_n++];
    snprintf(l.text, sizeof l.text, "%s", text);
    l.color = color;
}
}  // namespace

void StatsTick() {
    static ULONGLONG from = 0;
    static Counters base;
    const ULONGLONG t = GetTickCount64();
    if (from && t - from < 1000) return;
    const Counters c = CountersNow();
    if (from) {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        const int other = !g_now;
        g_rates[other] = RatesOf(base, c, (double)(t - from) / 1000.0, (double)f.QuadPart);
        g_now = other;
    }
    base = c;
    from = t;
}

void StatsLines(N3SectionStatus& o) {
    const RowHost& h = Host();
    const Rates& r = g_rates[g_now];
    char text[240];
    StatsText(r, text, sizeof text);
    Line(o, kGray, text);
    bool any = false;
    for (const ExpFix& x : h.exp) any |= x.applied;
    if (any && r.known) {
        ExpStatsText(r, text, sizeof text);
        Line(o, kGray, text);
    }
    char s[200];
    if (h.gpuStatus) {
        s[0] = 0;
        h.gpuStatus(s, 120);
        snprintf(text, sizeof text, "GPU: %s", s);
        if (s[0]) Line(o, kGray, text);
    }
    if (h.gpStatus) {  // GPU frame time and the top 5 passes
        s[0] = 0;
        h.gpStatus(s, sizeof s);
        snprintf(text, sizeof text, "GP: %s", s);
        if (s[0]) Line(o, kCyan, text);
    }
}

}  // namespace efrows
