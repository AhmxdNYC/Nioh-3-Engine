// breakoff_test.c - the seams of a string of attacks (ai/breakoff.h), with the claw master's own string from the log of 2026-12-23 14:01:30.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define RX_PURE_ONLY 1
#include "../../ai/breakoff.h"
typedef struct { uint32_t act; int atk, ms; } Seg;
static int run(const Seg* g, int n, int d0, int perSec, int reach) {   // returns the index of the segment at whose start he breaks off, -1 = never
    BoS s; memset(&s, 0, sizeof s); uint64_t t = 1000; float d = (float)d0;
    for (int i = 0; i < n; ++i) for (int e = 0; e < g[i].ms; e += 16) { t += 16; d += (float)perSec * 0.016f; if (BoStep(&s, g[i].act, g[i].atk, (float)e * 0.06f, (int)d, reach, 0, t)) return i; }
    return -1;
}
int main(void) {
    const Seg claw[] = {{0x468, 1, 160}, {0x6274, 1, 516}, {0x6275, 1, 531}, {0x6276, 1, 547}, {0x622A, 0, 375}};
    assert(run(claw, 5, 200, 0, 450) == -1);      // you stay in front of him: the string is his
    assert(run(claw, 5, 600, 0, 450) == 1);       // you are away: over at the first seam
    assert(run(claw, 5, 300, 300, 450) == 2);     // you run at 3 m/s: at the seam after you left his reach
    assert(run(claw, 5, 900, -600, 450) == -1);   // he comes nearer by more than 1 m per attack: the string carries him to you
    const Seg one[] = {{0x468, 1, 900}, {0x3, 0, 500}, {0x468, 1, 900}}; assert(run(one, 3, 800, 0, 450) == -1);   // single attacks (a leap from afar) are never cut
    const Seg gap[] = {{0x468, 1, 400}, {0x3, 0, 64}, {0x469, 1, 400}}; assert(run(gap, 3, 800, 0, 450) == 2);      // a frame or two of something else does not end a string
    const Seg loop[] = {{0x62DD, 1, 800}, {0x62DE, 1, 96}, {0x62DD, 1, 800}}; assert(run(loop, 3, 700, 0, 450) == 1);
    {   // the same act starting over is a seam too
        BoS s; memset(&s, 0, sizeof s); uint64_t t = 1000; int hit = 0; for (int i = 0; i < 120; ++i) { t += 16; hit += BoStep(&s, 0x62DD, 1, (float)(i % 48), 700, 450, 0, t); } assert(hit == 2); }
    {   // nothing can hit you (iframe.h): the string ends at its next seam, however near you are; the blow that is under way is never cut
        BoS q; memset(&q, 0, sizeof q); uint64_t t = 1000; int at = -1; for (int i = 0; i < 90; ++i) { t += 16; const int seg = i / 30; const int r = BoStep(&q, 0x4E3B + (uint32_t)seg, 1, (float)(i % 30), 150, 450, i >= 10, t); if (r && at < 0) { at = i; assert(r == 2); } } assert(at == 30);
        memset(&q, 0, sizeof q); for (int i = 0; i < 90; ++i) { t += 16; assert(!BoStep(&q, 0x4E3B + (uint32_t)(i / 30), 1, (float)(i % 30), 150, 450, 0, t)); }
        memset(&q, 0, sizeof q); for (int i = 0; i < 30; ++i) { t += 16; assert(!BoStep(&q, 0x4E3B, 1, (float)i, 150, 450, 1, t)); } }
    puts("breakoff_test: ok"); return 0;
}
