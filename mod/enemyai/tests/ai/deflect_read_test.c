// deflect_read_test.c - pattern read for the enemy deflect (deflect_read.h). Acts are the player's real katana ids from the 2026-12-05 logs:
// 0x6248 low light (frame 14), 0x6249 its 2nd hit, 0x624A 3rd, 0x620A mid heavy (27), 0x61CC high light (17), 0x6216 mid (18).
#include <stdio.h>
#include "../../ai/deflect_read.h"
static int fails;
#define EQ(a, b) do { long long _a = (long long)(a), _b = (long long)(b); if (_a != _b) { printf("FAIL %s:%d %s = %lld, want %lld\n", __FILE__, __LINE__, #a, _a, _b); ++fails; } } while (0)
static const DrCfg C = { 3, 7000, 10000, 5 };
static void feed(DrHist* h, const uint32_t* a, const uint32_t* t, int n) { DrClear(h); for (int i = 0; i < n; ++i) DrPush(h, a[i], t[i]); }
int main(void) {
    DrHist h; DrRead r;
    // REPEAT: same light 3x back to back, 4th is read
    { const uint32_t a[] = { 0x6248, 0x6248, 0x6248 }, t[] = { 0, 900, 1800 }; feed(&h, a, t, 3);
      r = DrCheck(&h, 0x6248, 2700, &C); EQ(r.kind, DR_REPEAT); EQ(r.count, 3); EQ(r.spanMs, 2700);
      r = DrCheck(&h, 0x620A, 2700, &C); EQ(r.kind, DR_NONE); }                       // a different attack is not read
    // REPEAT broken up by other attacks inside 7 s
    { const uint32_t a[] = { 0x6248, 0x620A, 0x6248, 0x61CC, 0x6248 }, t[] = { 0, 1000, 2500, 4000, 5500 }; feed(&h, a, t, 5);
      r = DrCheck(&h, 0x6248, 6500, &C); EQ(r.kind, DR_REPEAT); EQ(r.count, 3); }
    // only 2 within the window (first one 7.5 s ago) -> no read
    { const uint32_t a[] = { 0x6248, 0x620A, 0x6248, 0x6248 }, t[] = { 0, 3000, 5000, 6000 }; feed(&h, a, t, 4);
      r = DrCheck(&h, 0x6248, 7500, &C); EQ(r.kind, DR_NONE); }
    // only 2 repeats -> no read (needs 3 of evidence)
    { const uint32_t a[] = { 0x6248, 0x6248 }, t[] = { 0, 800 }; feed(&h, a, t, 2); r = DrCheck(&h, 0x6248, 1600, &C); EQ(r.kind, DR_NONE); }
    // ROTATION of 4: A B C D A B C D -> next A read, with the cycle as evidence
    { const uint32_t a[] = { 0x6248, 0x620A, 0x61CC, 0x6216, 0x6248, 0x620A, 0x61CC, 0x6216 }, t[] = { 0, 1000, 2000, 3000, 4000, 5000, 6000, 7000 }; feed(&h, a, t, 8);
      r = DrCheck(&h, 0x6248, 8000, &C); EQ(r.kind, DR_ROTATION); EQ(r.cycle, 4); EQ(r.acts[0], 0x6248); EQ(r.acts[3], 0x6216); EQ(r.spanMs, 8000);
      r = DrCheck(&h, 0x620A, 8000, &C); EQ(r.kind, DR_NONE);                           // B now breaks the loop's order -> not predicted
      r = DrCheck(&h, 0x6248, 10500, &C); EQ(r.kind, DR_NONE); }                        // two cycles took longer than 10 s -> stale
    // ROTATION read from the middle of the loop (C D A B C D A B -> C)
    { const uint32_t a[] = { 0x61CC, 0x6216, 0x6248, 0x620A, 0x61CC, 0x6216, 0x6248, 0x620A }, t[] = { 0, 900, 1800, 2700, 3600, 4500, 5400, 6300 }; feed(&h, a, t, 8);
      r = DrCheck(&h, 0x61CC, 7200, &C); EQ(r.kind, DR_ROTATION); EQ(r.cycle, 4); }
    // same 3-hit light string twice (a combo loop) -> next string start read as a rotation of 3
    { const uint32_t a[] = { 0x6248, 0x6249, 0x624A, 0x6248, 0x6249, 0x624A }, t[] = { 0, 300, 600, 1500, 1800, 2100 }; feed(&h, a, t, 6);
      r = DrCheck(&h, 0x6248, 3000, &C); EQ(r.kind, DR_ROTATION); EQ(r.cycle, 3); }
    // varied offence: no loop, no 3 repeats -> never read
    { const uint32_t a[] = { 0x6248, 0x620A, 0x61CC, 0x6216, 0x6249, 0x620A, 0x6248 }, t[] = { 0, 900, 1800, 2700, 3600, 4500, 5400 }; feed(&h, a, t, 7);
      EQ(DrCheck(&h, 0x61CC, 6300, &C).kind, DR_NONE); EQ(DrCheck(&h, 0x6216, 6300, &C).kind, DR_NONE); }
    // 2-act alternation A B A B -> A read as rotation of 2
    { const uint32_t a[] = { 0x6248, 0x620A, 0x6248, 0x620A }, t[] = { 0, 1000, 2000, 3000 }; feed(&h, a, t, 4); r = DrCheck(&h, 0x6248, 4000, &C); EQ(r.kind, DR_ROTATION); EQ(r.cycle, 2); }
    // cleared history (after a deflect) -> must be read again
    DrClear(&h); EQ(DrCheck(&h, 0x6248, 100, &C).kind, DR_NONE);
    // history overflow keeps the newest
    DrClear(&h); for (int i = 0; i < 40; ++i) DrPush(&h, (uint32_t)(0x6000 + i), (uint32_t)(i * 100)); EQ(h.n, DR_HIST); EQ(h.ev[DR_HIST - 1].act, 0x6000 + 39);
    EQ(DrKindName(DR_ROTATION)[0], 'R');
    printf(fails ? "deflect_read_test: %d FAILED\n" : "deflect_read_test: all passed\n", fails);
    return fails != 0;
}
