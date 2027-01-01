// boss_curse_test: BcStep (ai/boss_curse.h): on which Journeys an added boss is cursed, once each time he comes, never by chance. No game needed.
#define RX_PURE_ONLY 1
#include <stdio.h>
#include "../../ai/boss_curse.h"
static int bad;
#define CK(c) do { if (!(c)) { ++bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
// he stands there for n looks; the curse is on him after the call number takes (0 = never). Returns how often the game was asked
static int Stand(int on, int journey, int cursed, int takes, int n) { uint8_t st = 0; int asked = 0; for (int i = 0; i < n; ++i) if (BcStep(on, journey, cursed, &st)) { ++asked; if (asked == takes) cursed = 1; } CK(journey ? st == BC_DONE : st == 1); return asked; }
int main(void) {
    for (int j = 1; j <= 5; ++j) for (int k = 0; k < 100; ++k) CK(Stand(1, j, 0, 1, 50) == (j == 3 || j == 4));   // always, and only where the game has a curse
    for (int j = 1; j <= 5; ++j) { CK(!Stand(0, j, 0, 1, 50)); CK(!Stand(1, j, 1, 1, 50)); }   // the row is off; he has one already
    CK(Stand(1, 4, 0, 0, 50) == BC_TRIES && Stand(1, 4, 0, 2, 50) == 2);   // it does not stay on him: three times, then left alone
    CK(!Stand(1, 0, 0, 1, 50)); { uint8_t st = 0; CK(!BcStep(1, 4, 0, &st) && BcStep(1, 4, 0, &st) && !BcStep(1, 4, 1, &st) && st == BC_DONE && !BcStep(1, 4, 0, &st)); }   // not on the first look; later the game may take it off (a grapple): nothing is put back
    { uint8_t st = 0; for (int i = 0; i < 9; ++i) CK(!BcStep(1, 0, 0, &st)); CK(BcStep(1, 3, 0, &st)); }   // the Journey could not be read at first
    // the game's mark is off: he is asked for once more if he has no curse, not if he has one, and not for ever
    { uint8_t st = BC_DONE, bars = 0; CK(BcAgain(0, &st, &bars) && BcStep(1, 4, 0, &st) && !BcStep(1, 4, 1, &st) && st == BC_DONE); CK(BcAgain(1, &st, &bars) && st == BC_DONE && !BcStep(1, 4, 1, &st)); int n = 2; while (BcAgain(0, &st, &bars)) ++n; CK(n == BC_BARS); }
    CK(!BcDue(0, 0) && !BcDue(1999, 0) && BcDue(2000, 0) && !BcDue(2250, 1) && BcDue(10000, 1) && !BcDue(60000, 2));   // the later looks: 2 s and 10 s, each once
    if (!bad) puts("boss_curse_test: ok"); return bad != 0; }
