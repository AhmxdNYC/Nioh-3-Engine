// scream_test.c - [Scream]: what a scream is, when it got you, one follow-up and then a rest (ai/scream.h)
#include <stdio.h>
#include "../../ai/scream.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    CK(SxIs(0x1CC7B723u, 0x4E4C, 100) && !SxIs(0x1CC7B723u, 0x4E4C, 60) && !SxIs(0x1CC7B723u, 0x4E4C, 200) && !SxIs(0x1CC7B723u, 0x4E48, 100) && SxIs(0x61A5D7A6u, 0x4E57, 60) && !SxIs(0x14868F0Au, 0x4E4C, 100)); for (int i = 0; i < (int)(sizeof kSx / sizeof kSx[0]); ++i) CK(SxFile(kSx[i].file) && kSx[i].from < kSx[i].to);
    SxState s = {0}; uint64_t t = 10000;
    CK(SxStep(&s, 1, 0, t, 180, 6000) == SX_NONE);                                              // it sounds, you are not held (guard, dodge)
    CK(SxStep(&s, 0, 1, t, 180, 6000) == SX_NONE && SxStep(&s, 1, 1, t + 300, 180, 6000) == SX_NONE);   // a blow of somebody else, the scream comes later: not its hold
    SxStep(&s, 0, 0, t += 1000, 180, 6000); CK(SxStep(&s, 1, 1, t, 180, 6000) == SX_GOT && SxStep(&s, 1, 1, t + 100, 180, 6000) == SX_NONE && SxStep(&s, 0, 1, t + 180, 180, 6000) == SX_GO && SxStep(&s, 0, 1, t + 1500, 180, 6000) == SX_GO && SxStep(&s, 0, 1, t + 1700, 180, 6000) == SX_NONE);
    SxStep(&s, 0, 0, t += 2000, 180, 6000); CK(SxStep(&s, 1, 1, t, 180, 6000) == SX_GOT && SxStep(&s, 1, 0, t + 100, 180, 6000) == SX_NONE && SxStep(&s, 1, 0, t + 300, 180, 6000) == SX_NONE);   // free again: nobody comes
    CK(SxStep(&s, 1, 1, t += 1000, 180, 6000) == SX_GOT && SxStep(&s, 1, 1, t + 200, 180, 6000) == SX_GO); SxDone(&s, t + 200); CK(SxStep(&s, 1, 1, t + 220, 180, 6000) == SX_NONE);
    SxStep(&s, 0, 0, t + 900, 180, 6000); CK(SxStep(&s, 1, 1, t + 1000, 180, 6000) == SX_NONE); SxStep(&s, 0, 0, t + 6100, 180, 6000); CK(SxStep(&s, 1, 1, t + 6300, 180, 6000) == SX_GOT);
    printf(fails ? "scream_test: %d FAILED\n" : "scream_test: all ok\n", fails); return fails != 0; }
