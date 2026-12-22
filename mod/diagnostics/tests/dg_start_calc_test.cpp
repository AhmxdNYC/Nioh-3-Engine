// dg_start_calc_test.cpp - the start rule (../dg_start_calc.h). Built and run by build.bat.
#include <cstdio>
#include "../dg_start_calc.h"
using namespace dgstart;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main() {
    const Seen none{}, allLoaded{false, false, false, true}, starting{true, true, false, false}, done{true, true, true, false}, silent{true, false, false, false};
    CHECK(MayStart(none, 0, 0) == Go::kWait);               // EngineFix may still be loading
    CHECK(MayStart(none, kGraceMs - 1, 0) == Go::kWait);
    CHECK(MayStart(none, kGraceMs, 0) == Go::kAlone);       // it is not installed
    CHECK(MayStart(allLoaded, 0, 0) == Go::kAlone);         // switched off or not installed
    CHECK(MayStart(Seen{true, true, false, true}, 0, 0) == Go::kWait);  // it feeds and still installs
    CHECK(MayStart(starting, 0, 0) == Go::kWait);
    CHECK(MayStart(starting, 60000, kSessionMs - 1) == Go::kWait);
    CHECK(MayStart(starting, 60000, kSessionMs) == Go::kFed);
    CHECK(MayStart(done, 0, 0) == Go::kFed);
    CHECK(MayStart(silent, 0, 0) == Go::kFed);
    printf(g_fail ? "dg_start_calc: %d FAILED\n" : "dg_start_calc: ALL OK\n", g_fail);
    return g_fail != 0;
}
