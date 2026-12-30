// axe_loop_test.c - ai/axe_loop.h: which move it is, where in it he is, when who leaves and when the answers land. Run from mod/enemyai.
#include <stdio.h>
#define RX_PURE_ONLY 1
#include "../../ai/axe_loop.h"
static int fails, checks;
#define CK(x) do { ++checks; if (!(x)) { ++fails; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)
int main(void) {
    int p = -1; CK(AlFind(5310, 0xDD8A, 0, &p) == 0 && p == AL_START); CK(AlFind(5311, 0xDD8A, 0, &p) == 0 && p == AL_LOOP); CK(AlFind(5312, 0xDD8A, 0, &p) == 0 && p == AL_END); CK(AlFind(5313, 0xDD8A, 0, &p) < 0 && AlFind(5310, 0xAC06, 0, &p) < 0 && AlFind(5513, 0xDD8A, 0, &p) < 0);
    CK(AlFind(5001, 0xCE12, 0, &p) < 0 && AlFind(5002, 0xCE12, 1, &p) == 1 && p == AL_LOOP && AlFind(5012, 0x9EDC, 1, &p) > 0 && p == AL_END);   // the others only when asked for
    // the usual start begins at frame 40 of its animation: the counter may show that or begin at 0
    CK(AlFrame(0x63BD, 0, 0) == 40 && AlFrame(0x63BD, 1.5f, 10) == 50 && AlFrame(0x63BD, 41, 45) == 45); CK(AlFrame(0x63FD, 0, 12) == 12); CK(AlFrame(0x63BF, 0.8f, 4) == 12 && AlFrame(0x63BF, 9, 12) == 12);
    CK(AlEta(40, 66, 70) > 600 && AlEta(40, 66, 70) < 640); CK(AlEta(0, 66, 150) > 715 && AlEta(0, 66, 150) < 750); CK(AlEta(50, 40, 100) < 0 && AlEta(0, 60, 0xFFFF) == 1000 && AlEta(0, 60, 0) == 1000);
    for (int i = 0; i < AL_N; ++i) { CK(AlLand(&kAl[i], 0) == kAl[i].last + 8 && AlLand(&kAl[i], 1) >= kAl[i].free_ && AlLand(&kAl[i], 1) <= kAl[i].free_ + 4); for (int k = 1; k < 6; ++k) CK(AlLand(&kAl[i], k) >= AlLand(&kAl[i], k - 1)); CK(AlLand(&kAl[i], 9) == AlLand(&kAl[i], 1) + 8); CK(AlFind(kAl[i].mo + 2, kAl[i].skill, 1, &p) == i && p == AL_END); CK(kAl[i].reach < AL_REACH_MAX && kAl[i].last < kAl[i].free_); }
    CK(AlPct(70, 0, -1) == 70 && AlPct(0xFFFF, -1, -1) == 100 && AlPct(200, 0, 8) == 100 && AlPct(200, 5, -1) == 100);
    CK(AlLand(&kAl[0], 0) == 40);   // the moment he may act again: the blades are over since frame 32, the armour since 34
    CK(AlReach(330, 250) == 330 && AlReach(330, 340) == 360 && AlReach(330, 600) == AL_REACH_MAX && AlReach(330, 5000) == 330);
    CK(!AlOut(AL_START, 0, 0, 0) && AlOut(AL_START, 0, 0, 1) && AlOut(AL_START, 0, 1, 0) && !AlOut(AL_LOOP, 700, 0, 1) && AlOut(AL_LOOP, 900, 0, 0) && AlOut(AL_LOOP, 100, 2, 0));
    printf("%d checks, %d failed\n", checks, fails); return fails != 0; }
