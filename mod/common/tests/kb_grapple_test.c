#include <stdio.h>
#include "../kb_grapple_calc.h"
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    KbGrState s = {0};
    CHECK(!KbGrappleStep(&s, 0, 0, 100, 1000));
    CHECK(!KbGrappleStep(&s, 1, 0, 100, 1100));     // break starts
    CHECK(KbGrappleStep(&s, 1, 1, 100, 1200));      // finisher while broken: grapple
    CHECK(!KbGrappleStep(&s, 1, 1, 100, 1300));     // held: counted once
    KbGrState d = {0};
    KbGrappleStep(&d, 1, 0, 100, 0);
    CHECK(!KbGrappleStep(&d, 1, 1, 1, 50));         // HP floor death blow: not a grapple
    KbGrState n = {0};
    CHECK(!KbGrappleStep(&n, 0, 1, 100, 10));       // finisher with no break: not a grapple
    KbGrState w = {0};
    KbGrappleStep(&w, 1, 0, 100, 1000); KbGrappleStep(&w, 0, 0, 100, 2000);  // break ended at 2000
    CHECK(KbGrappleStep(&w, 0, 4, 100, 3000));      // within 1.5 s of the break window
    KbGrState x = {0};
    KbGrappleStep(&x, 1, 0, 100, 1000); KbGrappleStep(&x, 0, 0, 100, 2000);
    CHECK(!KbGrappleStep(&x, 0, 4, 100, 3600));     // too late
    printf(fails ? "kb_grapple_test: %d failure(s)\n" : "kb_grapple_test: all OK\n", fails);
    return fails != 0;
}
