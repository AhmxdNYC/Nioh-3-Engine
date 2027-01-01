// slots_test.c - [GroupAI] attack slots (ai/slots.h), no game: limits, gap, readiness, calling the next one, shots, being hit, a simulated fight.
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../../ai/slots.h"
static SlCfg G = {3, 8, 4, 300, 800, 1500, 2600, 200, 400, 3};
static SlTab T; static uint64_t now = 100000;
static void Reset(int live) { memset(&T, 0, sizeof T); T.live = live; now += 100000; }
static void See(uint64_t c, int st, int d, float a) { SlMeasure(&T, c, st, 0, d, a, now); SlE* e = SlFind(&T, c); e->aware = e->able = 1; }
int main(void) {
    // the limit, the gap, the bigger fight
    Reset(5); for (int i = 1; i <= 5; ++i) See(i, SL_ST_FREE, 300, 60.0f * i);
    assert(SlAsk(&T, &G, 1, 300, 0, 1, 300, now) == SL_ALLOW && SlAsk(&T, &G, 2, 300, 0, 1, 300, now) == SL_GAP); now += 300;
    assert(SlAsk(&T, &G, 2, 300, 0, 1, 300, now) == SL_ALLOW); now += 300; assert(SlAsk(&T, &G, 3, 300, 0, 1, 300, now) == SL_ALLOW); now += 300;
    assert(SlAsk(&T, &G, 4, 300, 0, 1, 300, now) == SL_FULL && SlFind(&T, 4)->wantT == now && SlTaken(&T, &G, now, 0) == 3);
    T.live = 8; assert(SlAsk(&T, &G, 4, 300, 0, 1, 300, now) == SL_ALLOW); now += 300; assert(SlAsk(&T, &G, 5, 300, 0, 1, 300, now) == SL_FULL);
    // he asks again on his way in: still his slot; shots never count and are never refused
    assert(SlAsk(&T, &G, 1, 300, 0, 1, 300, now) == SL_ALLOW); assert(SlAsk(&T, &G, 6, 1200, 1, 1, 300, now) == SL_ALLOW && SlTaken(&T, &G, now, 0) == 4);
    // three swing, an archer 12 m away wants to loose: like a swordsman he loses his wish (as it was until 2026-12-31), with the bow drawn (shot) he keeps it and takes nobody's turn
    Reset(5); for (int i = 1; i <= 4; ++i) See(i, i < 4 ? SL_ST_SWING : SL_ST_FREE, i < 4 ? 250 : 1200, 60.0f * i); assert(SlTaken(&T, &G, now, 0) == 3 && !SlWish(&T, &G, 4, 1500, 300, now));
    SlMeasure(&T, 4, SL_ST_FREE, 1, 1200, 240, now); for (int k = 0; k < 40; ++k) { now += 16; for (int i = 1; i <= 3; ++i) See(i, SL_ST_SWING, 250, 60.0f * i); SlMeasure(&T, 4, k > 20 ? SL_ST_SWING : SL_ST_FREE, 1, 1200, 240, now); assert(SlWish(&T, &G, 4, 1500, 300, now) && SlAsk(&T, &G, 4, 1200, 1, 1, 300, now) == SL_ALLOW && SlTaken(&T, &G, now, 0) == 3); }
    // the same archer with others between him and you in a corridor (blk, lane.h) and every turn taken: the bow drawn, he is held back by neither, takes no turn and is not called; without the bow drawn blk holds him as everybody
    Reset(5); for (int i = 1; i <= 4; ++i) See(i, i < 4 ? SL_ST_SWING : SL_ST_FREE, i < 4 ? 250 : 1200, 60.0f * i); SlFind(&T, 4)->blk = 1; SlMeasure(&T, 4, SL_ST_FREE, 1, 1200, 240, now); assert(SlFind(&T, 4)->blk);
    for (int k = 0; k < 40; ++k) { now += 16; for (int i = 1; i <= 3; ++i) See(i, SL_ST_SWING, 250, 60.0f * i); SlMeasure(&T, 4, SL_ST_FREE, 1, 1200, 240, now); assert(SlWish(&T, &G, 4, 1500, 300, now) && SlAsk(&T, &G, 4, 1200, 1, 1, 300, now) == SL_ALLOW && SlTaken(&T, &G, now, 0) == 3 && SlNext(&T, &G, 0, 300, now) != 4); }
    Reset(5); See(1, SL_ST_SWING, 250, 0); See(4, SL_ST_FREE, 1200, 90); now += 1000; See(1, SL_ST_SWING, 250, 0); See(4, SL_ST_FREE, 1200, 90); SlFind(&T, 4)->blk = 1; assert(SlAsk(&T, &G, 4, 1200, 0, 1, 0, now) == SL_FAR); SlFind(&T, 4)->blk = 0; assert(SlAsk(&T, &G, 4, 1200, 0, 1, 0, now) == SL_ALLOW);
    // the last slot is not for somebody far away
    Reset(5); for (int i = 1; i <= 4; ++i) See(i, SL_ST_FREE, i == 3 ? 1200 : 300, 0);
    SlAsk(&T, &G, 1, 300, 0, 1, 0, now); SlAsk(&T, &G, 2, 300, 0, 1, 0, now); assert(SlAsk(&T, &G, 3, 1200, 0, 1, 0, now) == SL_FAR && SlAsk(&T, &G, 4, 300, 0, 1, 0, now) == SL_ALLOW);
    // a slot comes back: the swing is over (link time), he was hit (at once), he never got there (timeout), he is gone
    Reset(3); See(1, SL_ST_FREE, 300, 0); SlAsk(&T, &G, 1, 300, 0, 1, 0, now); See(1, SL_ST_SWING, 200, 0); now += 700; assert(SlHolds(SlFind(&T, 1), &G, now)); See(1, SL_ST_SWING, 200, 0);
    See(1, SL_ST_TAIL, 200, 0); assert(SlHolds(SlFind(&T, 1), &G, now + 100) && !SlHolds(SlFind(&T, 1), &G, now + 200));
    See(1, SL_ST_SWING, 200, 0); See(1, SL_ST_HIT, 200, 0); assert(!SlHolds(SlFind(&T, 1), &G, now));
    SlAsk(&T, &G, 1, 300, 0, 1, 0, now); assert(SlHolds(SlFind(&T, 1), &G, now + 1499) && !SlHolds(SlFind(&T, 1), &G, now + 1500));
    now += 5000; SlForget(&T, now, 1000); assert(!SlFind(&T, 1));
    // the next one: ready before not asked, the flank before the front, nobody while the gap runs or all slots are taken
    Reset(5); for (int i = 1; i <= 5; ++i) See(i, SL_ST_FREE, 300, 72.0f * i);
    assert(SlNext(&T, &G, 0, 300, now) == 0);                                          // nobody asked, not yet too quiet
    SlAsk(&T, &G, 1, 300, 0, 1, 0, now); SlAsk(&T, &G, 2, 300, 0, 1, 0, now); SlAsk(&T, &G, 3, 300, 0, 1, 0, now); now += 10; assert(SlAsk(&T, &G, 4, 300, 0, 1, 0, now) == SL_FULL && SlAsk(&T, &G, 5, 300, 0, 1, 0, now) == SL_FULL);
    for (int i = 1; i <= 5; ++i) See(i, i < 4 ? SL_ST_SWING : SL_ST_FREE, 300, 72.0f * i); assert(!SlNext(&T, &G, 0, 0, now)); now += 400; SlFind(&T, 5)->flank = 1;
    for (int i = 1; i <= 5; ++i) See(i, i == 2 ? SL_ST_HIT : i < 4 ? SL_ST_SWING : SL_ST_FREE, 300, 72.0f * i);
    assert(!SlNext(&T, &G, 0, 500, now)); assert(SlNext(&T, &G, 0, 300, now) == 5);     // 2 was hit: his slot goes to 5, who stands on the flank
    assert(SlAsk(&T, &G, 4, 300, 0, 1, 300, now) == SL_FULL && SlAsk(&T, &G, 5, 300, 0, 1, 300, now) == SL_ALLOW);   // the place is kept for the one called
    // too quiet: after PressMs somebody is called who did not ask; a fight of two is left to the tempo rules
    Reset(4); for (int k = 0; k < 2; ++k) { for (int i = 1; i <= 4; ++i) See(i, SL_ST_FREE, 300 + 100 * i, 0); const uint64_t c = SlNext(&T, &G, 0, 300, now); assert(k ? c == 1 : !c); now += 600; }
    Reset(2); for (int k = 0; k < 3; ++k) { See(1, SL_ST_FREE, 300, 0); See(2, SL_ST_FREE, 300, 0); assert(!SlNext(&T, &G, 0, 300, now)); now += 600; }
    // forced attacks: a slot, no gap
    Reset(5); for (int i = 1; i <= 5; ++i) See(i, SL_ST_FREE, 300, 0); for (int i = 1; i <= 3; ++i) assert(SlMay(&T, &G, i, now, 1)); assert(!SlMay(&T, &G, 4, now, 0) && SlMay(&T, &G, 2, now, 1));
    // his script only asks: the same answer, nothing booked
    Reset(5); See(1, SL_ST_FREE, 300, 0); assert(SlAsk(&T, &G, 1, 300, 0, 0, 300, now) == SL_ALLOW && !SlHolds(SlFind(&T, 1), &G, now) && !SlTaken(&T, &G, now, 0));
    // one call at a time: the second only when the first has his turn (review 2026-12-23: three calls in 50 ms, two of them refused)
    Reset(6); for (int i = 1; i <= 6; ++i) { See(i, SL_ST_FREE, 300, 60.0f * i); } T.lowT = now - 1000; { const uint64_t c = SlNext(&T, &G, 0, 300, now); assert(c); now += 16; for (int i = 1; i <= 6; ++i) See(i, SL_ST_FREE, 300, 60.0f * i); assert(!SlNext(&T, &G, 0, 300, now));
      assert(SlAsk(&T, &G, c, 300, 0, 1, 300, now) == SL_ALLOW); for (int k = 0; k < 25; ++k) { now += 16; for (int i = 1; i <= 6; ++i) See(i, SL_ST_FREE, 300, 60.0f * i); const uint64_t q = SlNext(&T, &G, 0, 300, now); assert(q != c); if (q) { assert(k > 10); break; } assert(k < 24); } }
    // a flanker in place comes unasked, but not again right after his attack, and not in a fight of two
    Reset(3); for (int i = 1; i <= 3; ++i) See(i, SL_ST_FREE, 300, 100.0f * i); SlFind(&T, 2)->flank = 1; assert(SlNext(&T, &G, 0, 300, now) == 2); See(2, SL_ST_SWING, 300, 0); now += 700; for (int i = 1; i <= 3; ++i) See(i, SL_ST_FREE, 300, 100.0f * i); T.lowT = 0; assert(!SlNext(&T, &G, 0, 300, now));
    Reset(2); See(1, SL_ST_FREE, 300, 0); See(2, SL_ST_FREE, 300, 90); SlFind(&T, 2)->flank = 1; assert(!SlNext(&T, &G, 0, 300, now));
    // a slow giant: 40 cm/s from 5 m, he keeps his turn while he comes closer (up to 8 s); one who does not get closer loses it, and his wish with it, and gets no new one at once
    Reset(5); See(1, SL_ST_FREE, 500, 0); assert(SlAsk(&T, &G, 1, 500, 0, 1, 0, now) == SL_ALLOW); for (int k = 0; k < 5000 / 16; ++k) { now += 16; See(1, SL_ST_FREE, 500 - k * 16 * 40 / 1000, 0); assert(SlHolds(SlFind(&T, 1), &G, now) && SlWish(&T, &G, 1, 1500, 0, now)); }
    Reset(5); See(1, SL_ST_FREE, 500, 0); SlAsk(&T, &G, 1, 500, 0, 1, 0, now); { int k = 0; for (; k < 200; ++k) { now += 16; See(1, SL_ST_FREE, 500, 0); if (!SlWish(&T, &G, 1, 1500, 0, now)) break; } assert(k > 90 && k < 180); assert(SlAsk(&T, &G, 1, 500, 0, 1, 0, now) == SL_FULL && !SlWish(&T, &G, 1, 1500, 0, now)); now += 750; See(1, SL_ST_FREE, 500, 0); assert(SlWish(&T, &G, 1, 1500, 0, now)); }
    // the hook's clock is a little ahead of the tick's: nothing wraps
    Reset(5); See(1, SL_ST_FREE, 300, 0); SlAsk(&T, &G, 1, 300, 0, 1, 0, now + 16); assert(SlHolds(SlFind(&T, 1), &G, now)); SlForget(&T, now, 1000); assert(SlFind(&T, 1));
    // more enemies than places in the table: whoever has a turn stays in it
    Reset(60); SlAsk(&T, &G, 1000, 300, 0, 1, 0, now); for (int i = 1; i <= 200; ++i) { now += 1; See(i, SL_ST_FREE, 300, 0); } assert(SlFind(&T, 1000) && SlHolds(SlFind(&T, 1000), &G, now));
    // a full table: the oldest entry goes, nothing breaks
    Reset(5); for (int i = 1; i <= 200; ++i) { now += 1; See(i, SL_ST_FREE, 300, 0); } assert(SlFind(&T, 200) && !SlFind(&T, 1)); assert(!SlGet(&T, 0, now));
    // a fight of 6 / 12 for 200 s: every enemy asks when his countdown is over, walks in, swings 0.7 s, recovers, is sometimes hit
    srand(7); for (int run = 0; run < 2; ++run) { const int N = run ? 12 : 6; Reset(N); static struct { int st; uint64_t t, ask; int atk; } e[13]; memset(e, 0, sizeof e); long hist[8] = {0}, steps = 0, refill = 0, nrefill = 0; uint64_t freeT = 0, last = 0, minGap = 1u << 30;
        for (int i = 1; i <= N; ++i) e[i].ask = now + rand() % 2000;
        for (int s = 0; s < 200000 / 16; ++s, now += 16) { int sw = 0;
            for (int i = 1; i <= N; ++i) { if (e[i].st == 1 && now >= e[i].t) { e[i].st = 2; e[i].t = now + 700; ++e[i].atk; if (last && now - last < minGap && now != last) minGap = now - last; last = now; } else if (e[i].st == 2 && now >= e[i].t) { e[i].st = 3; e[i].t = now + 500; } else if (e[i].st == 3 && now >= e[i].t) { e[i].st = 0; e[i].ask = now + 1200 + rand() % 2500; }
                if (e[i].st == 2 && rand() % 400 == 0) { e[i].st = 4; e[i].t = now + 600; } else if (e[i].st == 4 && now >= e[i].t) { e[i].st = 0; e[i].ask = now + 800; }
                See(i, e[i].st == 2 ? SL_ST_SWING : e[i].st == 3 ? SL_ST_TAIL : e[i].st == 4 ? SL_ST_HIT : SL_ST_FREE, 250 + 30 * i, 360.0f * i / N); sw += e[i].st == 2; }
            T.live = N; const uint64_t c = SlNext(&T, &G, 0, 300, now); if (c) e[c].ask = now;
            for (int i = 1; i <= N; ++i) if (!e[i].st && now >= e[i].ask) { if (SlAsk(&T, &G, i, 250 + 30 * i, 0, 1, 300, now) == SL_ALLOW) { e[i].st = 1; e[i].t = now + 100 + rand() % 500; } else e[i].ask = now + 900; }
            const int cap = SlCap(&G, N), tk = SlTaken(&T, &G, now, 0); assert(tk <= cap && sw <= cap); if (tk < cap) { if (!freeT) freeT = now; } else if (freeT) { refill += (long)(now - freeT); ++nrefill; freeT = 0; } ++hist[sw]; ++steps; }
        int lo = 1 << 30, hi = 0; for (int i = 1; i <= N; ++i) { if (e[i].atk < lo) lo = e[i].atk; if (e[i].atk > hi) hi = e[i].atk; }
        printf("  %d enemies: at once 0 %.0f%% 1 %.0f%% 2 %.0f%% 3 %.0f%% 4 %.0f%%, a free slot is taken after %.0f ms, attacks per enemy %d..%d\n", N, 100.0 * hist[0] / steps, 100.0 * hist[1] / steps, 100.0 * hist[2] / steps, 100.0 * hist[3] / steps, 100.0 * hist[4] / steps, (double)refill / (nrefill ? nrefill : 1), lo, hi);
        fflush(stdout); assert(hist[0] * 100 < steps * 16 && (hist[2] + hist[3] + hist[4]) * 100 > steps * 30 && lo * 3 >= hi && refill / (nrefill ? nrefill : 1) < 900); }
    // a bow or a gun only in hands that hold it: act 4F0A (motion 21021) on a swordsman (2110), a musketeer (21001), an archer (20001)
    assert(SlNoGun(2110, 21021) && !SlNoGun(21001, 21021) && SlNoGun(20001, 21021) && !SlNoGun(20001, 20122) && !SlNoGun(2110, 1121) && SlNoGun(21001, 8124) && SlNoGun(22005, 2110) && SlNoGun(14, 2110) && SlNoGun(14, 20) && SlNoGun(22001, 1502) && !SlNoGun(22001, 22005) && !SlHands(2110) && SlHands(14) && SlHands(22001) && !SlHands(24000) && SlNoGun(30210, 20122) && !SlNoGun(2110, 24000) && !SlNoGun(2110, -1));
    printf("slots_test ALL OK\n"); return 0;
}
