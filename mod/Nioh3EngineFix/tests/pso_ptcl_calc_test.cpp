// pso_ptcl_calc_test.cpp - perf/pso_ptcl_calc.h (the GPU particle kernel twin rules).
#include <cstdio>
#include "../../perf/pso_ptcl_calc.h"

static int g_fail = 0, g_n = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        ++g_n;                                                      \
        if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } \
    } while (0)

int main() {
    CHECK(!ptclcalc::Arm(0, 100, 100));
    CHECK(ptclcalc::Arm(1, 100, 100));
    CHECK(ptclcalc::Arm(0, 60, 100));
    CHECK(ptclcalc::Arm(0, 100, 80));
    int v = 0, s = 0;
    ptclcalc::Levels(false, 35, 60, &v, &s);
    CHECK(v == 100 && s == 60);  // no effect colour hook: visibility stays 100
    ptclcalc::Levels(true, 35, 60, &v, &s);
    CHECK(v == 35 && s == 60);
    ptclcalc::Levels(true, 0, 5, &v, &s);
    CHECK(v == 1 && s == 10);  // clamped like the ctx keys
    ptclcalc::Levels(true, 300, 300, &v, &s);
    CHECK(v == 100 && s == 100);
    CHECK(!ptclcalc::On(100, 100));
    CHECK(ptclcalc::On(99, 100) && ptclcalc::On(100, 25));
    CHECK(ptclcalc::Key(60, 80) == (60 << 8 | 80));
    CHECK(ptclcalc::Key(60, 80) != ptclcalc::Key(80, 60));
    const int32_t keys[3] = {ptclcalc::Key(60, 100), ptclcalc::Key(35, 80), ptclcalc::Key(15, 25)};
    CHECK(ptclcalc::FindTwin(keys, 3, ptclcalc::Key(35, 80)) == 1);
    CHECK(ptclcalc::FindTwin(keys, 3, ptclcalc::Key(35, 60)) == -1);
    CHECK(ptclcalc::FindTwin(keys, 0, keys[0]) == -1);
    printf("pso_ptcl_calc: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}
