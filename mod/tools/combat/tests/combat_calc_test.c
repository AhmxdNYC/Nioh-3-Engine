// combat_calc_test.c - the Combat tool's pure rules: user table order / gates / remove, the hit scale (moved from Practice's
// PstScaleDmg / PstSpeedScale with their asserts), the Boss Rush no-stacking rule, the speed pick, the lease and its owner.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../combat_calc.h"

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
static void f(void) { }

int main(void) {
    // ---- table ----
    static N3CbTable t;
    volatile long gate = 1;
    const int a = N3CbAdd(&t, N3CB_KIND_HP, N3CB_SCALE, 100, (void*)f, 0, 0, 0, "Training");
    const int b = N3CbAdd(&t, N3CB_KIND_HP, N3CB_SCALE, 50, (void*)f, 0, 0, &gate, "Other");
    const int c = N3CbAdd(&t, N3CB_KIND_HP, N3CB_SCALE, 100, (void*)f, 0, 0, 0, "Third");  // same order as a: after a (add order)
    const int d = N3CbAdd(&t, N3CB_KIND_HP, N3CB_OBSERVE, 0, (void*)f, 0, 0, 0, "Meter");
    CHECK(a > 0 && b > 0 && c > 0 && d > 0 && a != b && b != c);
    int o[N3CB_MAX];
    int n = N3CbOrder(&t, N3CB_KIND_HP, N3CB_SCALE, o, N3CB_MAX);
    CHECK(n == 3 && !strcmp(t.u[o[0]].owner, "Other") && !strcmp(t.u[o[1]].owner, "Training") && !strcmp(t.u[o[2]].owner, "Third"));
    gate = 0;  // a mod turned off: its callback is skipped at once
    n = N3CbOrder(&t, N3CB_KIND_HP, N3CB_SCALE, o, N3CB_MAX);
    CHECK(n == 2 && !strcmp(t.u[o[0]].owner, "Training"));
    CHECK(N3CbOrder(&t, N3CB_KIND_HP, N3CB_OBSERVE, o, N3CB_MAX) == 1);
    CHECK(N3CbOrder(&t, N3CB_KIND_KI, N3CB_SCALE, o, N3CB_MAX) == 0);
    CHECK(N3CbRemove(&t, a) == 1 && N3CbRemove(&t, a) == 0);
    CHECK(N3CbOrder(&t, N3CB_KIND_HP, N3CB_SCALE, o, N3CB_MAX) == 1 && N3CbCount(&t, N3CB_KIND_HP) == 3);
    CHECK(N3CbAdd(&t, N3CB_KIND_HP, 9, 0, (void*)f, 0, 0, 0, "x") == 0);           // bad stage
    CHECK(N3CbAdd(&t, N3CB_KIND_SPEED, N3CB_SCALE, 0, (void*)f, 0, 0, 0, "x") == 0);  // speed has one stage
    CHECK(N3CbAdd(&t, N3CB_KIND_HP, N3CB_PRE, 0, 0, 0, 0, 0, "x") == 0);             // no callback
    CHECK(N3CbAdd(&t, N3CB_KIND_KIBAR, 0, 0, (void*)f, (void*)f, 0, 0, "an owner name longer than the field") > 0);
    CHECK(N3CbAdd(&t, N3CB_KIND_KIBAR, 0, 300, 0, (void*)f, 0, 0, "no want") > 0);     // a Ki bar painter without a want: every walk
    CHECK(N3CbAdd(&t, N3CB_KIND_KIBAR, 0, 300, (void*)f, 0, 0, 0, "x") == 0);          // a want without a painter
    { static N3CbTable full; int k = 0; while (N3CbAdd(&full, N3CB_KIND_KI, N3CB_PRE, 0, (void*)f, 0, 0, 0, "k")) ++k; CHECK(k == N3CB_MAX); }

    // ---- scale (the old Practice asserts) ----
    CHECK(N3CbScaleDmg(400, 100) == 400 && N3CbScaleDmg(400, 200) == 800 && N3CbScaleDmg(400, 50) == 200 && N3CbScaleDmg(400, 0) == 0);
    CHECK(N3CbScaleDmg(1, 10) == 1 /* never rounds a real hit to 0 */ && N3CbScaleDmg(5, 25) == 1 && N3CbScaleDmg(7, 50) == 4);
    CHECK(N3CbScaleDmg(0, 500) == 0 && N3CbScaleDmg(-30, 500) == -30 /* heals untouched */);
    CHECK(N3CbScaleDmg(0x7FFFFFFF, 1000) == 0x7FFFFFFF /* no overflow */);
    CHECK(N3CbSpeedScale(100, 1.0f) == 1.0f && N3CbSpeedScale(50, 1.0f) == 0.5f && N3CbSpeedScale(200, 0.75f) == 1.5f);
    CHECK(N3CbSpeedScale(50, 0.0f) == 0.0f /* hit-stop stays 0 */ && N3CbSpeedScale(50, -1.0f) == -1.0f && N3CbSpeedScale(50, 1e9f) == 1e9f);

    // ---- Boss Rush on a hit: no stacking with Practice %, soul hits untouched, other pairs keep the users' % ----
    uint32_t fl;
    CHECK(N3CbRushHit(1, 150, N3CB_HIT_ATK_PLAYER, 1, 0, 290, 200, &fl) == 290 && fl == N3CB_HIT_RUSH_TO_BOSS);  // Practice 150 % replaced
    CHECK(N3CbRushHit(1, 80, N3CB_HIT_VIC_PLAYER, 0, 1, 100, 200, &fl) == 200 && fl == N3CB_HIT_RUSH_BY_BOSS);
    CHECK(N3CbRushHit(1, 100, N3CB_HIT_VIC_PLAYER, 0, 1, 100, 100, &fl) == 100 && fl == N3CB_HIT_RUSH_BY_BOSS);  // owns the hit even at 100 %
    CHECK(N3CbRushHit(1, 150, N3CB_HIT_ATK_PLAYER, 0, 0, 290, 200, &fl) == 150 && fl == 0);                       // not a rush boss
    CHECK(N3CbRushHit(1, 130, N3CB_HIT_SOUL_SUMMON, 1, 0, 290, 200, &fl) == 130 && fl == 0);                      // soul core: its own %
    CHECK(N3CbRushHit(1, 130, N3CB_HIT_SOUL_FORM | N3CB_HIT_ATK_PLAYER, 1, 0, 290, 200, &fl) == 130 && fl == 0);
    CHECK(N3CbRushHit(0, 150, N3CB_HIT_ATK_PLAYER, 1, 0, 290, 200, &fl) == 150 && fl == 0);                       // rush not live
    CHECK(N3CbRushHit(1, 100, N3CB_HIT_ATK_PLAYER | N3CB_HIT_VIC_PLAYER, 1, 1, 290, 200, &fl) == 100 && fl == 0); // self hit
    // the scale stage's result: Practice 'Damage I deal' 50 % on a non-rush target, the rush's x2.90 compensation on the rush boss
    CHECK(N3CbScaleDmg(400, N3CbRushHit(1, 50, N3CB_HIT_ATK_PLAYER, 0, 0, 290, 100, &fl)) == 200);
    CHECK(N3CbScaleDmg(400, N3CbRushHit(1, 50, N3CB_HIT_ATK_PLAYER, 1, 0, 290, 100, &fl)) == 1160);

    // ---- speed pick ----
    { const int u[2] = {100, 80}; CHECK(N3CbSpeedPick(130, 1, u, 2) == 130 && N3CbSpeedPick(130, 0, u, 2) == 80 && N3CbSpeedPick(0, 1, u, 2) == 80); }
    { const int u[1] = {100}; CHECK(N3CbSpeedPick(0, 0, u, 1) == 100 && N3CbSpeedPick(0, 0, 0, 0) == 100); }

    // ---- lease / owner ----
    CHECK(N3CbLeaseLive(1000, 1, 1000) && N3CbLeaseLive(1000, 1, 1000 + N3RUSH_LEASE_MS - 1) && !N3CbLeaseLive(1000, 1, 1000 + N3RUSH_LEASE_MS));
    CHECK(!N3CbLeaseLive(0, 1, 5) && !N3CbLeaseLive(1000, 0, 1500) && !N3CbLeaseLive(2000, 1, 1000));
    CHECK(N3CbOwnerMay("", 0, 10, "BossRush") && N3CbOwnerMay("BossRush", 1000, 1500, "BossRush"));
    CHECK(!N3CbOwnerMay("BossRush", 1000, 1500, "Other") && N3CbOwnerMay("BossRush", 1000, 1000 + N3RUSH_LEASE_MS, "Other"));

    {   // the boss list stays while it is asked for: the stamp can be 1 ms ahead of the tick that reads it, and the clock wraps after 49 days
        CHECK(N3CbAskedLately(1000, 1000 | 1, 5000) && N3CbAskedLately(1016, 1001, 5000) && N3CbAskedLately(6000, 1001, 5000));
        CHECK(!N3CbAskedLately(6001, 1001, 5000) && !N3CbAskedLately(1000, 0, 5000) && N3CbAskedLately(5, 0xFFFFFFFFu, 5000));
    }
    {   // the boss list merge: no 0 actor, no duplicate actor, never past max
        N3CbBoss l[3]; int n = 0;
        n = N3CbBlAdd(l, n, 3, 0xA0, 1); n = N3CbBlAdd(l, n, 3, 0, 2); n = N3CbBlAdd(l, n, 3, 0xA0, 3); n = N3CbBlAdd(l, n, 3, 0xB0, 4);
        CHECK(n == 2 && l[0].chr == 1 && l[1].actor == 0xB0 && l[1].name[0] == 0);
        n = N3CbBlAdd(l, n, 3, 0xC0, 5); n = N3CbBlAdd(l, n, 3, 0xD0, 6);
        CHECK(n == 3 && l[2].chr == 5);
    }
    if (g_fail) { printf("combat_calc_test: %d failed\n", g_fail); return 1; }
    printf("combat_calc_test: ok\n");
    return 0;
}
