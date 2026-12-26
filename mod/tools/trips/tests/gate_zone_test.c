// Return object gate zone (gate_zone.h), synthetic input, no game access.
#include <stdio.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
#include "../trips_gate_zone.h"

#define STEP(t, zone, may, page, nat, btn) GzStep(&s, t, zone, may, page, nat, btn, 300)
int main(void) {
    GzState s = {0}; int r;
    // walking in: mask from the first frame inside the zone, nothing opens without a button
    r = STEP(1000, 1, 1, 0, 0, 0); assert(r == GZ_MASK);
    // one press opens at once, its release does nothing more
    r = STEP(1010, 1, 1, 0, 0, 1); assert(r == (GZ_MASK | GZ_OPEN));
    r = STEP(1130, 1, 1, 0, 0, 0); assert(r == GZ_MASK);
    // our page is open: A presses belong to our menu, never re-open; mask stays on
    r = STEP(1500, 1, 1, 1, 0, 1); assert(r == GZ_MASK);
    r = STEP(1600, 1, 1, 1, 0, 0); assert(r == GZ_MASK);
    // the page was closed with the button still down: nothing until it was up and goes down again
    STEP(2000, 1, 1, 1, 0, 1); r = STEP(2050, 1, 1, 0, 0, 1); assert(r == GZ_MASK); r = STEP(2100, 1, 1, 0, 0, 0); assert(r == GZ_MASK);
    // a long press: opened once, on its first frame
    r = STEP(3000, 1, 1, 0, 0, 1); assert(r == (GZ_MASK | GZ_OPEN));
    r = STEP(3900, 1, 1, 0, 0, 1); assert(r == GZ_MASK); r = STEP(4000, 1, 1, 0, 0, 0); assert(r == GZ_MASK);
    // press outside the zone: no open, no mask after holdMs; walking in with it down opens nothing
    r = STEP(5000, 0, 1, 0, 0, 1); assert(r == 0);
    r = STEP(5100, 1, 1, 0, 0, 1); assert(r == GZ_MASK); r = STEP(5200, 1, 1, 0, 0, 0); assert(r == GZ_MASK);
    // the same where a press may not open yet (after a Boss Rush, away from the object), then may
    r = STEP(5300, 1, 0, 0, 0, 1); assert(r == GZ_MASK); r = STEP(5400, 1, 1, 0, 0, 1); assert(r == GZ_MASK); STEP(5500, 1, 1, 0, 0, 0);
    // leaving the zone keeps the mask holdMs (no flicker gap), then drops it
    r = STEP(6000, 1, 1, 0, 0, 0); assert(r == GZ_MASK);
    r = STEP(6200, 0, 1, 0, 0, 0); assert(r == GZ_MASK);
    r = STEP(6400, 0, 1, 0, 0, 0); assert(r == 0);
    // safety net: a native modal appears while at the gate with our page open -> GZ_NATIVE once, no mask, no open,
    // and every A (answering the native box) passes to the game without re-opening our page
    r = STEP(7000, 1, 1, 1, 1, 0); assert(r == GZ_NATIVE);
    r = STEP(7050, 1, 1, 0, 1, 1); assert(r == 0);
    r = STEP(7150, 1, 1, 0, 1, 0); assert(r == 0);
    r = STEP(7200, 1, 1, 0, 1, 1); assert(r == 0);
    // box answered and gone with A still down: neither that nor its release opens our page
    r = STEP(7300, 1, 1, 0, 0, 1); assert(r == GZ_MASK);
    r = STEP(7350, 1, 1, 0, 0, 0); assert(r == GZ_MASK);
    // next press works again, a second one within 800 ms opens nothing
    r = STEP(9000, 1, 1, 0, 0, 1); assert(r == (GZ_MASK | GZ_OPEN)); STEP(9100, 1, 1, 0, 0, 0);
    r = STEP(9200, 1, 1, 0, 0, 1); assert(r == GZ_MASK); STEP(9300, 1, 1, 0, 0, 0);
    // the object appears with the button down (from the fight): nothing until it was up once
    memset(&s, 0, sizeof s); r = STEP(20000, 1, 1, 0, 0, 1); assert(r == GZ_MASK); r = STEP(20500, 1, 1, 0, 0, 1); assert(r == GZ_MASK);
    STEP(20600, 1, 1, 0, 0, 0); r = STEP(20700, 1, 1, 0, 0, 1); assert(r == (GZ_MASK | GZ_OPEN));
    puts("gate_zone_test: ok");
    return 0;
}
