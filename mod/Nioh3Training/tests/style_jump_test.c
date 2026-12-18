// style_jump.h: airborne test, jump grace, Jump Dodge!, the air bonus candidate.
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include "../../style_meter/style_jump.h"
static int g_checks;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } ++g_checks; } while (0)
#define DT 16.7
#define GROUND 15000.f

typedef struct { int takeoffs, landed, holdTicks, dodges; float peak; } Sum;
static int g_ja;  // human 2026-11-29: the player's action is a jump action (JumpActs)
// One tick. y = feet height.
static void Tick(SmJump* j, const SmJumpCfg* c, double* t, float y, float dist, int hurt, int win, int took, uint64_t use, Sum* s) {
    SmJumpOut o; SmJumpStep(j, c, *t, DT, 1, y, dist, hurt, 0, win, took, use, g_ja, &o);
    s->takeoffs += o.takeoff; s->landed += o.landed; s->holdTicks += o.hold; s->dodges += o.dodge; if (o.landed) s->peak = o.peakCm;
    *t += DT;
}
static void Stand(SmJump* j, const SmJumpCfg* c, double* t, int ticks, float dist, uint64_t use, Sum* s) { for (int i = 0; i < ticks; ++i) Tick(j, c, t, GROUND, dist, 0, 0, 0, use, s); }
// A jump: up at 600 cm/s, gravity 2000 cm/s^2 (peak 90 cm, ~0.6 s). winFrom..winTo = ticks with a boss window open; useAt / use2 = a move
// started at that tick (0 = none).
static void Jump(SmJump* j, const SmJumpCfg* c, double* t, float dist, int hurt, int winFrom, int winTo, int took, uint64_t use0, int useAt, uint64_t use1, Sum* s) {
    g_ja = 1;
    for (int i = 0; ; ++i) {
        const double a = i * DT / 1000.0; float y = GROUND + (float)(600.0 * a - 1000.0 * a * a);
        if (i > 0 && y <= GROUND) { y = GROUND; g_ja = 0; }  // the landing action (25451) is not a jump action
        const int win = i >= winFrom && i < winTo;
        Tick(j, c, t, y, dist, hurt, win, took && win, useAt && i >= useAt ? use1 : use0, s);
        if (i > 0 && y <= GROUND) break;
    }
    g_ja = 0;
}
int main(void) {
    SmJumpCfg c; SmJumpCfgDefaults(&c);
    CHECK(c.on && c.minCm == 40 && c.graceMs == 500 && c.x2Pct == 200 && c.pts == 45.f && c.nearCm == 500);
    {   // human 2026-11-30: BossHighPauseCm: the boss over a double jump above the player's ground pauses the drain until it is back down
        SmJump h = {0}; h.groundOk = 1; h.ground = 100.f;
        CHECK(SM_BOSS_HIGH_CM == 300);
        CHECK(!SmBossHigh(&h, 300, 1, 100.f) && !SmBossHigh(&h, 300, 1, 400.f) && SmBossHigh(&h, 300, 1, 401.f));
        CHECK(!SmBossHigh(&h, 300, 0, 900.f) && !SmBossHigh(&h, 0, 1, 900.f));  // height unknown / off
        h.air = 1; CHECK(SmBossHigh(&h, 300, 1, 450.f));  // measured from the ground the player jumped from, not their feet in the air
        h.groundOk = 0; CHECK(!SmBossHigh(&h, 300, 1, 900.f));
    }
    SmJump j = {0}; SmJumpReset(&j); double t = 0; Sum s = {0};  // = {0}: SmJumpReset keeps the counters (x2Moves was stack garbage: flaky)
    // standing, a roll that lifts the feet 20 cm: never in the air
    Stand(&j, &c, &t, 10, 300.f, 1, &s);
    for (int i = 0; i < 20; ++i) Tick(&j, &c, &t, GROUND + (i < 10 ? 2.f * i : 2.f * (20 - i)), 300.f, 0, 0, 0, 1, &s);
    CHECK(s.takeoffs == 0 && s.holdTicks == 0);
    // walking up a slope (60 cm/s): the ground follows, no takeoff
    for (int i = 0; i < 120; ++i) Tick(&j, &c, &t, GROUND + 1.f * i, 300.f, 0, 0, 0, 1, &s);
    CHECK(s.takeoffs == 0);
    Stand(&j, &c, &t, 10, 300.f, 1, &s);  // back down (follows down at once)
    CHECK(j.ground == GROUND);
    // 1. a jump near a boss: one takeoff, drain held 500 ms (30 ticks), landed, peak ~90 cm
    s = (Sum){0}; Jump(&j, &c, &t, 300.f, 0, -1, -1, 0, 2, 0, 0, &s);
    CHECK(s.takeoffs == 1 && s.landed == 1 && s.holdTicks >= 28 && s.holdTicks <= 31);
    CHECK(s.peak > 80.f && s.peak < 95.f);
    // far from the boss (6 m): no grace
    s = (Sum){0}; Stand(&j, &c, &t, 5, 600.f, 2, &s); Jump(&j, &c, &t, 600.f, 0, -1, -1, 0, 2, 0, 0, &s);
    CHECK(s.takeoffs == 1 && s.holdTicks == 0);
    // knocked up by a hit (hurt gate): no grace, no Jump Dodge!
    s = (Sum){0}; Stand(&j, &c, &t, 5, 300.f, 2, &s); Jump(&j, &c, &t, 300.f, 1, 5, 15, 0, 2, 0, 0, &s); Stand(&j, &c, &t, 5, 300.f, 2, &s);
    CHECK(s.takeoffs == 1 && s.holdTicks == 0 && s.dodges == 0);
    // 2. a boss window open during the jump, no damage: Jump Dodge! when it closes
    s = (Sum){0}; Stand(&j, &c, &t, 5, 300.f, 2, &s); Jump(&j, &c, &t, 300.f, 0, 6, 14, 0, 2, 0, 0, &s);
    CHECK(s.dodges == 1);
    // ... damage in the window: none
    s = (Sum){0}; Stand(&j, &c, &t, 5, 300.f, 2, &s); Jump(&j, &c, &t, 300.f, 0, 6, 14, 1, 2, 0, 0, &s);
    CHECK(s.dodges == 0);
    // ... boss far: none
    s = (Sum){0}; Stand(&j, &c, &t, 5, 700.f, 2, &s); Jump(&j, &c, &t, 700.f, 0, 6, 14, 0, 2, 0, 0, &s);
    CHECK(s.dodges == 0);
    // ... window only while standing: none
    s = (Sum){0}; for (int i = 0; i < 10; ++i) Tick(&j, &c, &t, GROUND, 300.f, 0, i < 8, 0, 2, &s);
    CHECK(s.dodges == 0);
    // ... window opens on the ground, the player jumps through its end: counts (it was in the air during it)
    s = (Sum){0}; for (int i = 0; i < 4; ++i) Tick(&j, &c, &t, GROUND, 300.f, 0, 1, 0, 2, &s);
    Jump(&j, &c, &t, 300.f, 0, 0, 8, 0, 2, 0, 0, &s);
    CHECK(s.dodges == 1);
    // 3. air bonus: Jump Dodge! paid mid-air, then an air attack (use 10): x2 for use 10 only
    s = (Sum){0}; Stand(&j, &c, &t, 5, 300.f, 2, &s);
    {   int i = 0; SmJumpOut o; int paid = 0, x2 = 0, x2other = 0;
        for (;; ++i) {
            const double a = i * DT / 1000.0; float y = GROUND + (float)(600.0 * a - 1000.0 * a * a); if (i > 0 && y <= GROUND) y = GROUND;
            const uint64_t use = i < 16 ? 2 : 10;
            SmJumpStep(&j, &c, t, DT, 1, y, 300.f, 0, 0, i >= 3 && i < 10, 0, use, 1, &o); t += DT;
            if (o.dodge) { SmJumpArm(&j, use); paid = 1; CHECK(j.armed && j.cand == 0); }
            if (SmJumpX2Pct(&j, &c, use) == 200) { x2++; if (use != 10) x2other++; if (i == 20) SmJumpPaid(&j); }
            if (i > 0 && y <= GROUND) break;
        }
        CHECK(paid && x2 > 0 && x2other == 0 && j.candPaid);
        // after landing, the bonus move keeps it until it ends; the next move gets nothing
        CHECK(SmJumpX2Pct(&j, &c, 10) == 200);
        Stand(&j, &c, &t, 3, 300.f, 11, &s);
        CHECK(SmJumpX2Pct(&j, &c, 11) == 100 && j.cand == 0 && !j.armed);
        CHECK(j.x2Moves == 1);
    }
    // the move already started in the air when the dodge is paid is the candidate
    {   SmJumpOut o; Stand(&j, &c, &t, 5, 300.f, 2, &s);
        for (int i = 0; ; ++i) {
            const double a = i * DT / 1000.0; float y = GROUND + (float)(600.0 * a - 1000.0 * a * a); if (i > 0 && y <= GROUND) y = GROUND;
            const uint64_t use = i < 6 ? 2 : 20;
            SmJumpStep(&j, &c, t, DT, 1, y, 300.f, 0, 0, i >= 3 && i < 10, 0, use, 1, &o); t += DT;
            if (o.dodge) { SmJumpArm(&j, use); CHECK(j.cand == 20); }
            if (i > 0 && y <= GROUND) break;
        }
        // it scored nothing; it ends after the landing: no new candidate
        Stand(&j, &c, &t, 3, 300.f, 21, &s);
        CHECK(j.cand == 0 && SmJumpX2Pct(&j, &c, 21) == 100);
    }
    // human 2026-12-05: an air move started in the air, the window closes after the landing: the still-playing air move takes the bonus
    {   SmJumpOut o; Stand(&j, &c, &t, 5, 300.f, 2, &s); int paidAfterLanding = 0, landedAt = -1;
        for (int i = 0; i < 40; ++i) {
            const double a = i * DT / 1000.0; float y = GROUND + (float)(600.0 * a - 1000.0 * a * a); if (i > 0 && y <= GROUND) y = GROUND;
            const uint64_t use = i < 8 ? 2 : 40;  // 40 = the air move, started mid-air, plays on after the landing
            SmJumpStep(&j, &c, t, DT, 1, y, 300.f, 0, 0, i >= 3 && i < (landedAt >= 0 ? landedAt + 3 : 100), 0, use, i < 8, &o); t += DT;
            if (o.landed && landedAt < 0) landedAt = i;
            if (o.dodge) { SmJumpArm(&j, use); paidAfterLanding = !j.air; CHECK(j.cand == 40); break; }
        }
        CHECK(landedAt >= 0 && paidAfterLanding && SmJumpX2Pct(&j, &c, 40) == 200);
        Stand(&j, &c, &t, 3, 300.f, 41, &s);
        CHECK(j.cand == 0 && SmJumpX2Pct(&j, &c, 41) == 100);
        // the same, but the move after the landing is a new one (not started in the air): no bonus
        Stand(&j, &c, &t, 5, 300.f, 2, &s); landedAt = -1;
        for (int i = 0; i < 40; ++i) {
            const double a = i * DT / 1000.0; float y = GROUND + (float)(600.0 * a - 1000.0 * a * a); if (i > 0 && y <= GROUND) y = GROUND;
            const uint64_t use = landedAt >= 0 ? 51 : 2;
            SmJumpStep(&j, &c, t, DT, 1, y, 300.f, 0, 0, i >= 3 && i < (landedAt >= 0 ? landedAt + 3 : 100), 0, use, i < 8, &o); t += DT;
            if (o.landed && landedAt < 0) landedAt = i;
            if (o.dodge) { SmJumpArm(&j, landedAt >= 0 ? 51 : 2); CHECK(!j.armed && j.cand == 0); break; }
        }
        CHECK(SmJumpX2Pct(&j, &c, 51) == 100);
    }
    // a candidate that scores nothing in the air is replaced by the next air move
    {   SmJumpOut o; Stand(&j, &c, &t, 5, 300.f, 2, &s); int sawB = 0;
        for (int i = 0; ; ++i) {
            const double a = i * DT / 1000.0; float y = GROUND + (float)(600.0 * a - 1000.0 * a * a); if (i > 0 && y <= GROUND) y = GROUND;
            const uint64_t use = i < 12 ? 2 : i < 18 ? 30 : 31;
            SmJumpStep(&j, &c, t, DT, 1, y, 300.f, 0, 0, i >= 3 && i < 10, 0, use, 1, &o); t += DT;
            if (o.dodge) SmJumpArm(&j, use);
            if (use == 31 && SmJumpX2Pct(&j, &c, 31) == 200) sawB = 1;
            if (i > 0 && y <= GROUND) break;
        }
        CHECK(sawB);
    }
    // off: nothing
    {   SmJumpCfg o = c; o.on = 0; SmJump k; SmJumpReset(&k); Sum z = {0}; double tt = 0;
        Stand(&k, &o, &tt, 5, 300.f, 2, &z); Jump(&k, &o, &tt, 300.f, 0, 6, 14, 0, 2, 0, 0, &z);
        CHECK(z.takeoffs == 0 && z.dodges == 0 && z.holdTicks == 0); }
    // landing on a ledge (feet stay 60 cm up, still): landed after ~150 ms, ground moves up
    {   SmJump k; SmJumpReset(&k); Sum z = {0}; double tt = 0;
        Stand(&k, &c, &tt, 5, 300.f, 2, &z);
        g_ja = 1; for (int i = 0; i < 10; ++i) Tick(&k, &c, &tt, GROUND + 8.f * i, 300.f, 0, 0, 0, 2, &z); g_ja = 0;
        for (int i = 0; i < 15; ++i) Tick(&k, &c, &tt, GROUND + 72.f, 300.f, 0, 0, 0, 2, &z);
        CHECK(z.takeoffs == 1 && z.landed == 1 && k.ground == GROUND + 72.f); }
    // human 2026-11-29 (DoP 00:39:52): a dodge (not a jump action) that lifts the feet 65 cm over uneven ground, a boss window open
    // through it: no takeoff, no grace, no Jump Dodge! (the i-frame Dodge! stays a Dodge!)
    {   SmJump k; SmJumpReset(&k); Sum z = {0}; double tt = 0; g_ja = 0;
        Stand(&k, &c, &tt, 5, 300.f, 2, &z);
        for (int i = 0; i < 14; ++i) Tick(&k, &c, &tt, GROUND + 5.f * i, 300.f, 0, i >= 2 && i < 10, 0, 3, &z);
        for (int i = 0; i < 10; ++i) Tick(&k, &c, &tt, GROUND + 65.f, 300.f, 0, 0, 0, 3, &z);
        CHECK(z.takeoffs == 0 && z.dodges == 0 && z.holdTicks == 0 && k.ground == GROUND + 65.f);
        // the same rise with a jump action: a takeoff
        SmJump m; SmJumpReset(&m); Sum w = {0}; double tm = 0; Stand(&m, &c, &tm, 5, 300.f, 2, &w);
        g_ja = 1; for (int i = 0; i < 14; ++i) Tick(&m, &c, &tm, GROUND + 5.f * i, 300.f, 0, 0, 0, 3, &w); g_ja = 0;
        CHECK(w.takeoffs == 1); }
    // human 2026-11-29 (12:24-12:26): a single jump whose feet height never moves (25459 -> 25463, 650 ms): the jump action is the takeoff,
    // the drain is held JumpGraceMs, the player is in the air the whole jump (a boss window in it = Jump Dodge!), landed when the action ends
    {   SmJump k; SmJumpReset(&k); Sum z = {0}; double tt = 0; SmJumpOut o; int hold = 0, dodge = 0, airAll = 1;
        Stand(&k, &c, &tt, 5, 150.f, 2, &z);
        for (int i = 0; i < 46; ++i) { SmJumpStepEx(&k, &c, tt, DT, 1, GROUND, 150.f, 0, 0, i >= 10 && i < 20, 0, 2, i < 7 ? 25459u : 25463u, 0, &o); tt += DT;
            hold += o.hold; dodge += o.dodge; z.takeoffs += o.takeoff; z.landed += o.landed; if (!k.air) airAll = 0; }
        CHECK(z.takeoffs == 1 && z.landed == 0 && airAll && hold >= 28 && hold <= 31 && dodge == 1);
        SmJumpStepEx(&k, &c, tt, DT, 1, GROUND, 150.f, 0, 0, 0, 0, 3, 0, 0, &o); tt += DT;  // landing action 25451
        CHECK(o.landed && !k.air && k.takeoffs >= 1);
        // a double jump: 25459 -> 25463 -> 25467 (the height steps up 200 cm at once and stays flat): one airtime, a new grace at 25467
        SmJump m; SmJumpReset(&m); double tm = 0; int h2 = 0, offs = 0, lands = 0;
        for (int i = 0; i < 5; ++i) { SmJumpStepEx(&m, &c, tm, DT, 1, GROUND, 150.f, 0, 0, 0, 0, 2, 0, 0, &o); tm += DT; }
        for (int i = 0; i < 90; ++i) { const uint32_t a = i < 7 ? 25459u : i < 40 ? 25463u : 25467u;
            SmJumpStepEx(&m, &c, tm, DT, 1, i < 40 ? GROUND : GROUND + 200.f, 150.f, 0, 0, 0, 0, 2, a, a == 25467u, &o); tm += DT;
            offs += o.takeoff; lands += o.landed; if (i >= 40) h2 += o.hold; }
        CHECK(offs == 1 && lands == 0 && m.air && h2 >= 28 && h2 <= 31);
        // the far rule still applies: no grace at 6 m
        SmJump f; SmJumpReset(&f); double tf = 0; int hf = 0;
        for (int i = 0; i < 40; ++i) { SmJumpStepEx(&f, &c, tf, DT, 1, GROUND, 600.f, 0, 0, 0, 0, 2, i < 3 ? 0u : 25463u, 0, &o); tf += DT; hf += o.hold; }
        CHECK(f.air && hf == 0); }
    printf("style_jump_test: all %d checks passed\n", g_checks);
    return 0;
}
