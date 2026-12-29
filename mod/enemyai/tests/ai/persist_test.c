// persist_test.c - persist.h: what every group got is remembered until the game is closed.
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "../../ai/persist.h"
static int fails, n;
#define CK(c) do { ++n; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static void Clear(void) { memset(g_ps, 0, sizeof g_ps); g_ps_n = 0; g_ps_on = 1; }
int main(void) {
    const uint64_t P = 0x96000014B9ull, Q = 0x96000014BAull; const uint32_t gaki[2] = {3842, 3842}, nin[3] = {12014, 931704, 188177}, boss[1] = {602798};
    Clear();
    // two gaki at camp 7: the same two after a load, only once per visit
    PsRec* r = PsPut(P, 7, 1000, 2000, 0, PS_ADDS, 2, gaki, 2, 100); CK(r && r->na == 2 && r->a[0] == 3842 && r->a[1] == 3842 && (r->used & PS_ADDS));
    CK(PsFind(P, 7, 1000, 2000, 0, PS_ADDS) == r && !PsFind(P, 7, 1000, 2000, 0, PS_BOSS));     // the boss part is still open
    CK(!PsFind(Q, 7, 1000, 2000, 0, PS_ADDS));                                                  // another mission: its own memory
    CK(!PsFind(P, 860, 1500, 2000, 0, PS_ADDS));                                                // same visit: the pocket next to it decides for itself (as without the box)
    PsHandle(PsRef(r, PS_ADDS, 1), 0x2000C75C); CK(r->ha[1] == 0x2000C75C && !r->ha[0]);
    PsLoad(); CK(!r->used && !r->ha[1] && r->na == 2 && r->done == PS_ADDS);
    CK(PsFind(P, 860, 1500, 2000, 0, PS_ADDS) == r);                                            // next visit: the pocket is the same group
    CK(!PsFind(P, 860, 1000, 6100, 0, PS_ADDS) && !PsFind(P, 8, 1500, 2000, 1, PS_ADDS));       // over 40 m away: no; a base answers only for itself
    // late ones: they come after the others in a[], count with them, and a new decision starts without any
    { static const uint32_t l[2] = {11, 12}, f[2] = {1, 2}; PsRec* r = PsPut(P, 77, 500000, 0, 0, PS_ADDS, 2, f, 2, 100); CK(r && !r->nl && PsLate(r, l, 2) == 2 && r->na == 4 && r->nl == 2 && r->a[2] == 11 && r->a[3] == 12); r = PsPut(P, 77, 500000, 0, 0, PS_ADDS, 2, f, 2, 200); CK(r->na == 2 && r->nl == 0); }
    // a group that got adds speaks for 20 m around it, one that got none only for 15 m
    { static const uint32_t f[2] = {1, 2}; PsPut(P, 78, 600000, 0, 0, PS_ADDS, 2, f, 2, 100); PsRec* z = PsPut(P, 79, 700000, 0, 0, PS_ADDS, 2, 0, 0, 100); PsLoad(); CK(!(z->done & PS_ADDS) && !PsFind(P, 879, 701400, 0, 0, PS_ADDS));   /* got nothing: rolls again */ z->done |= PS_ADDS; z->src = 1; CK(!PsFind(P, 879, 701400, 0, 0, PS_ADDS)); PsLoad(); CK(z->done & PS_ADDS);   /* unless a spawn code said so */ z->src = 0; CK(PsFind(P, 878, 601900, 0, 0, PS_ADDS) && !PsFind(P, 878, 602100, 0, 0, PS_ADDS) && PsFind(P, 879, 701400, 0, 0, PS_ADDS) && !PsFind(P, 879, 701600, 0, 0, PS_ADDS)); }
    PsRec* e = PsPut(P, 9, 90000, 0, 0, PS_ADDS, 1, 0, 0, 100); CK(e && e->na == 0 && PsFind(P, 9, 90000, 0, 0, PS_ADDS) == e);
    // a pocket under two names: its own answer comes first, even when the camp is nearer
    PsRec* a = PsPut(P, 20, 0, 0, 0, PS_ADDS, 1, nin, 3, 100); PsRec* b = PsPut(P, 900, 100, 0, 0, PS_ADDS, 1, 0, 0, 100); PsLoad(); CK(PsFind(P, 900, 100, 0, 0, PS_ADDS) == a && !(b->done & PS_ADDS) && PsFind(P, 20, 0, 0, 0, PS_ADDS) == a);
    // boss part: caps count the ones that do not stand yet
    PsPut(P, 20, 0, 0, 0, PS_BOSS, 0, boss, 1, 100); CK(PsWaiting(P, 0, 0, 10000, PS_BOSS, 0) == 0); PsLoad(); CK(PsWaiting(P, 0, 0, 10000, PS_BOSS, 0) == 1 && PsWaiting(P, 20000, 0, 10000, PS_BOSS, 0) == 0 && PsWaiting(P, 0, 0, 10000, PS_BOSS, 1) == 0 && PsWaiting(P, 0, 0, 1000, PS_ADDS, 0) == 3);
    a->used |= PS_BOSS; CK(PsWaiting(P, 0, 0, 10000, PS_BOSS, 0) == 0); g_ps_on = 0; a->used = 0; CK(PsWaiting(P, 0, 0, 10000, PS_BOSS, 0) == 0); g_ps_on = 1;
    // walking away without a load: over 150 m for the reset time, then it is placed again; handles stay
    Clear(); r = PsPut(P, 7, 0, 0, 0, PS_ADDS, 2, gaki, 2, 1000); PsHandle(PsRef(r, PS_ADDS, 0), 5);
    PsTick(P, 14000, 0, 200000, 120000); CK(r->used && r->seen == 200000); PsTick(P, 16000, 0, 310000, 120000); CK(r->used); PsTick(Q, 16000, 0, 900000, 120000); CK(r->used);
    PsTick(P, 16000, 0, 320001, 120000); CK(!r->used && !r->fresh && r->ha[0] == 5);
    r->used = PS_ADDS;
    // a different kind of group: wait 10 s, then nothing this visit; the memory stays
    CK(PsFits(r, PS_ADDS, 2, 0, 5000) == 1 && PsFits(r, PS_ADDS, 1, 1, 5000) == 0 && PsFits(r, PS_ADDS, 1, 1, 14999) == 0 && PsFits(r, PS_ADDS, 1, 1, 15000) == -1 && r->na == 2);
    CK(PsFits(r, PS_ADDS, 2, 0, 16000) == 1 && r->mis[0] == 0 && PsFits(r, PS_ADDS, 0, 0, 16000) == 1);
    PsPut(P, 7, 0, 0, 0, PS_BOSS, 0, boss, 1, 1000); CK(PsFits(r, PS_BOSS, 2, 0, 20000) == 0 && PsFits(r, PS_BOSS, 1, 1, 21000) == 1);
    // rolled again with the box off: overwritten, not doubled
    PsPut(P, 7, 0, 0, 0, PS_ADDS, 1, nin, 3, 1000); CK(g_ps_n == 1 && r->na == 3 && r->kind == 1 && r->a[2] == 188177 && !r->ha[0] && r->nb == 1);
    { uint32_t many[12]; for (int i = 0; i < 12; ++i) many[i] = (uint32_t)i + 1; PsPut(P, 7, 0, 0, 0, PS_ADDS, 1, many, 12, 1); CK(r->na == PS_MAXA && r->b[0] == 602798); }
    // references: every slot of every record finds its way back
    Clear(); for (int i = 0; i < PS_N; ++i) CK(PsPut(P, i, (float)i, 0, 0, PS_ADDS, 1, nin, 3, 1) != 0); CK(!PsPut(P, PS_N, 0, 0, 0, PS_ADDS, 1, nin, 3, 1) && g_ps_n == PS_N);
    for (int i = 0; i < PS_N; i += 97) { for (int k = 0; k < PS_MAXA; ++k) PsHandle(PsRef(&g_ps[i], PS_ADDS, k), 100u + (uint32_t)k); for (int k = 0; k < PS_MAXB; ++k) PsHandle(PsRef(&g_ps[i], PS_BOSS, k), 200u + (uint32_t)k); CK(g_ps[i].ha[7] == 107 && g_ps[i].hb[0] == 200 && g_ps[i].hb[3] == 203 && g_ps[i].na == 3); }
    PsHandle(0, 9); PsHandle(PS_N * 32 + 1, 9); CK(g_ps[0].ha[0] == 100);
    {   // places of their own: kept over a load and a long walk, one each for adds and bosses, gone when the ground was bad or the record is somebody else's
        memset(g_ps, 0, sizeof g_ps); g_ps_n = 0; const uint32_t a[3] = {1, 2, 3}, b[1] = {4}; PsRec* r = PsPut(7, 5, 0, 0, 0, PS_ADDS, 1, a, 3, 10); PsPut(7, 5, 0, 0, 0, PS_BOSS, 1, b, 1, 10); const float p[3] = {1, 2, 3}, q[3] = {4, 5, 6};
        const int r1 = PsRef(r, PS_ADDS, 1), rb = PsRef(r, PS_BOSS, 0); CK(!PsHomeOf(r1) && !PsHomeOf(rb) && !PsHomeOf(0) && !PsHomeOf(99999)); PsHomeSet(r1, p); PsHomeSet(rb, q); PsHomeSet(0, p); PsHomeSet(99999, p);
        CK(PsHomeOf(r1) && !memcmp(PsHomeOf(r1), p, 12) && PsHomeOf(rb) && !memcmp(PsHomeOf(rb), q, 12) && !PsHomeOf(PsRef(r, PS_ADDS, 0)) && !PsHomeOf(PsRef(r, PS_ADDS, 2)) && !PsHomeOf(PsRef(r, PS_BOSS, 1)));
        PsLoad(); PsTick(7, 1e6f, 1e6f, 1000000, 10); CK(PsHomeOf(r1) && PsHomeOf(rb)); PsPut(7, 5, 0, 0, 0, PS_ADDS, 1, a, 3, 20); CK(PsHomeOf(r1) != 0); PsHomeSet(r1, 0); CK(!PsHomeOf(r1) && PsHomeOf(rb)); r->place = 0; r->owner = -1; PsPut(8, 6, 0, 0, 0, PS_ADDS, 1, a, 3, 30); CK(!PsHomeOf(rb)); }
    printf("persist_test: %d checks, %d failed\n", n, fails); return fails != 0;
}
