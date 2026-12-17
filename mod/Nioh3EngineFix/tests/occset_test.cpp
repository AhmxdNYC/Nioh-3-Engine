// occset_test.cpp - OccCensus per-request node set (#921).
#include <cstdio>
#include "../src/occset.h"
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main() {
    occset::Set s;
    s.NewRequest();
    CHECK(s.Add(occset::BoxKey(1, 2, 3)) == 1);
    CHECK(s.Add(occset::BoxKey(1, 2, 3)) == 0);  // same box again in the same request = repeat
    CHECK(s.Add(occset::BoxKey(3, 2, 1)) == 1);
    s.NewRequest();                               // next request forgets everything
    CHECK(s.Add(occset::BoxKey(1, 2, 3)) == 1);
    // 256 distinct keys fill the table, the 257th reports full; repeats still found
    s.NewRequest();
    int fresh = 0, full = 0;
    for (uint32_t i = 0; i < 300; ++i) {
        const int r = s.Add(occset::BoxKey(i, i * 7 + 1, i * 13 + 5));
        fresh += r == 1;
        full += r == 2;
    }
    CHECK(fresh == 256);
    CHECK(full == 44);
    CHECK(s.Add(occset::BoxKey(0, 1, 5)) == 0);
    // generation wrap clears the table
    s.gen = 0xFFFFFFFFu;
    s.NewRequest();
    CHECK(s.gen == 1);
    CHECK(s.Add(occset::BoxKey(0, 1, 5)) == 1);
    printf(fails ? "occset_test FAIL %d\n" : "occset_test PASS\n", fails);
    return fails != 0;
}
