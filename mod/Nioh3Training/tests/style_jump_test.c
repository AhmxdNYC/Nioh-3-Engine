// style_jump.h: airborne test, jump grace, Jump Dodge!, the air bonus candidate.
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include "../src/style_jump.h"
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
        if (i > 0 && y <= GROUND) y = GROUND;
        const int win = i >= winFrom && i < winTo;
        Tick(j, c, t, y, dist, hurt, win, took && win, useAt && i >= useAt ? use1 : use0, s);
        if (i > 0 && y <= GROUND) break;
    }
    g_ja = 0;
}
int main(void) {
    SmJumpCfg c; SmJumpCfgDefaults(&c);
    CHECK(c.on && c.minCm == 40 && c.graceMs == 500 && c.x2Pct == 200 && c.pts == 45.f && c.nearCm == 500);
    SmJump j; SmJumpReset(&j); double t = 0; Sum s = {0};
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
    printf("style_jump_test: all %d checks passed\n", g_checks);
    return 0;
}
