// human 2026-12-03 boss HP / Ki numbers: geometry and text (boss_numbers.h).
#include <assert.h>
#include <string.h>
#include "boss_numbers.h"
int main(void) {
    char a[64], b[64];
    BnGroup(1234567, a, sizeof a); assert(!strcmp(a, "1,234,567"));
    BnGroup(999, a, sizeof a); assert(!strcmp(a, "999"));
    BnGroup(0, a, sizeof a); assert(!strcmp(a, "0"));
    BnLines(0, 412000, 525473, 2950.4f, 3472.0f, a, sizeof a, b, sizeof b);
    assert(!strcmp(a, "HP 412,000 / 525,473 (78%)") && !strcmp(b, "Ki 2950 / 3472"));
    BnLines('B', 0, 0, 0.0f / 0.0f, -1.0f, a, sizeof a, b, sizeof b);
    assert(!strcmp(a, "B HP 0 / 0 (0%)") && !strcmp(b, "  Ki 0 / 0"));
    BnGeo g = BnGeom(2560, 1600, 672, 66);  // letterboxed: picture 2560 x 1440 at y 80
    assert(g.x == 1720 && g.top == 80 + 95 && g.fontPx == 29);
    g = BnGeom(1920, 1080, 672, 66); assert(g.x == 1290 && g.top == 71 && g.fontPx == 22);
    g = BnGeom(3440, 1440, 672, 66); assert(g.x == 440 + 1720 && g.top == 95);  // pillarbox
    // human 2026-12-18: HUD boss sanity (real Depths boss vs the 3.0.2 wrong-object read)
    assert(BnSane(354320, 354320, 3510.0f, 3510.0f) && BnSane(0, 153361, -200.0f, 2790.0f));
    assert(!BnSane(140697264607888ull, 1570895874336ull, 0.0f, 100.0f) && !BnSane(10, 0, 1.0f, 1.0f) && !BnSane(11, 10, 1.0f, 1.0f));
    assert(!BnSane(5, 10, 0.0f / 0.0f, 100.0f) && !BnSane(5, 10, 1.0f, 0.0f) && !BnSane(5, 10, -200.0f, 100.0f));
    return 0;
}
