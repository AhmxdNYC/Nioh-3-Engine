// still_test.c - who stands for how long (still.h)
#define RX_PURE_ONLY
#include "../../ai/still.h"
#include <stdio.h>
static int bad;
#define CHECK(x) do { if (!(x)) { ++bad; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
int main(void) {
    StlE e = {0}; uint64_t t = 1000; int ms = 0;
    for (; t <= 3100; t += 100) ms = StlStep(&e, 7, 100, 200, 1, t);
    CHECK(ms == 2100 && StlDue(&e, ms, 2000, 0, 0, t) && !StlDue(&e, 1999, 2000, 0, 0, t) && !StlDue(&e, ms, 0, 0, 0, t));
    CHECK(StlStep(&e, 7, 130, 230, 1, t) > 2000); CHECK(StlStep(&e, 7, 150, 200, 1, t) == 0 && StlStep(&e, 7, 150, 200, 1, t + 500) == 500);   // a shuffle on the spot is standing, a step is not
    CHECK(StlStep(&e, 7, 150, 200, 0, t + 600) == 0 && StlStep(&e, 7, 150, 200, 1, t + 700) == 0 && StlStep(&e, 7, 150, 200, 1, t + 900) == 200);   // busy: the clock starts again when he is free
    e.next = t + 5000; CHECK(!StlDue(&e, 9000, 2000, 0, 0, t + 4999) && StlDue(&e, 9000, 2000, 0, 0, t + 5000));
    CHECK(StlStep(&e, 8, 150, 200, 1, t) == 0 && e.next == 0);   // somebody else in his place
    // nobody comes while nothing can hit you, the first one 400 ms after it, the next one later
    CHECK(!StlDue(&e, 2500, 2000, t, 0, t) && !StlDue(&e, 2500, 2000, t, 0, t + STL_AFTER - 1) && StlDue(&e, 2500, 2000, t, 0, t + STL_AFTER));
    CHECK(!StlDue(&e, 2500, 2000, 0, t, t + STL_APART - 1) && StlDue(&e, 2500, 2000, 0, t, t + STL_APART));
    printf(bad ? "still_test: %d FAILED\n" : "still_test: ok\n", bad); return bad != 0;
}
