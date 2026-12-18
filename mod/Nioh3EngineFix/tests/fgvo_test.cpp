// fgvo_test.cpp - FGVO (#168806) window math (src/fgvo_calc.h)
#include <cmath>
#include <cstdio>
#include "../../perf/fgvo_calc.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
static bool Near(double a, double b) { return std::fabs(a - b) < 1e-9; }

int main() {
    fgvo::Acc a;
    fgvo::Row r = fgvo::Summ(a, 0, 30);   // nothing yet: no divide by zero
    CHECK(Near(r.callsPerPresent, 0) && Near(r.usPerCall, 0) && Near(r.usPerPresent, 0) && Near(r.msPerSec, 0));
    for (int i = 0; i < 1800; ++i) fgvo::AddCall(a, i % 2 ? 300.0 : 100.0);   // 60 calls/s for 30 s, mean 200 us
    fgvo::AddCall(a, -5);                                                    // clock glitch counts as 0
    CHECK(a.calls == 1801 && Near(a.maxUs, 300) && Near(a.sumUs, 360000));
    r = fgvo::Summ(a, 3600, 30);   // FG ON: 2 Presents per VideoOut call
    CHECK(Near(r.presentsPerSec, 120));
    CHECK(Near(r.callsPerPresent, 1801.0 / 3600));
    CHECK(Near(r.usPerCall, 360000.0 / 1801));
    CHECK(Near(r.usPerPresent, 100));
    CHECK(Near(r.msPerSec, 12));
    r = fgvo::Summ(a, 1800, 0);    // zero-length window: per-second rates use 1 s
    CHECK(Near(r.presentsPerSec, 1800) && Near(r.usPerPresent, 200));
    printf(g_fail ? "fgvo_test: %d FAILED\n" : "fgvo_test: ALL PASS\n", g_fail);
    return g_fail ? 1 : 0;
}
