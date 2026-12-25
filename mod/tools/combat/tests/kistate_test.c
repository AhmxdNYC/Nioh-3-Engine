// kistate_test.c - what the heat on the boss Ki bar is told about the fight (combat_kistate.h): a wave, slow time, nothing.
// The states come from the real beat (rush_beat.h N3BeatStep) in a made-up fight.  build.bat runs it.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../rush_beat.h"
#include "../ki_creep_calc.h"
static N3RushBeat g_rush_bt; static float g_press; static float CbRushPressure(void) { return g_press; }
static double RushMs(void) { return 0; }
static int g_ntg; static struct { uint64_t hc, K; } g_tg[4]; static int g_down; static int RushDown(uint64_t K) { return K && g_down; }
#include "../combat_kistate.h"
static int g_bad, g_n;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main(void) {
    N3RushBeat* b = &g_rush_bt; N3BeatReset(b, 1);
    CHECK(CbRushHeat() == 0);                                                                        // no boss
    g_ntg = 1; g_tg[0].hc = 100; g_tg[0].K = 1; CHECK(CbRushHeat() == 0);                            // no pressure: Ki break, no fight, dead
    g_press = 0.2f; CHECK(CbRushHeat() == 0.2f);
    b->inited = 1; b->open = 1; b->openLeft = 900; for (int w = 0; w < 12; ++w) { b->st.waves = w; CHECK(CbRushHeat() == 0); }  // slow time: clean, however late in the fight
    b->attacking = 1; CHECK(CbRushHeat() == 0.2f); b->openFree = 200; CHECK(CbRushHeat() == 0); b->attacking = 0; b->openFree = 0;   // the heavy attack still plays: his string may run on
    b->openLeft = KS_BACK_MS; CHECK(CbRushHeat() == 0.2f);                                           // he comes again
    b->openLeft = 600; b->why = N3BE_STAGGER; CHECK(CbRushHeat() == 0.2f); b->why = N3BE_BREAK; CHECK(CbRushHeat() == 0);
    g_press = 0.5f; b->open = 0; g_tg[0].hc = 0; CHECK(CbRushHeat() == 0); g_ntg = 2; g_tg[1].hc = 5; CHECK(CbRushHeat() == 0.5f);  // dead; one of two
    b->useTimed = 1; b->kind = N3R_NONE; CHECK(CbRushHeat() > 0 && CbRushHeat() < 0.2f); b->kind = N3R_OD; CHECK(CbRushHeat() > 0.9f); g_tg[1].K = 7; g_down = 1; CHECK(CbRushHeat() == 0);
    b->useTimed = 0; g_down = 0; g_press = 0.6f; b->evOn = 1; b->evKind = 0; CHECK(CbRushHeat() == 0); b->evKind = 2; b->evLeft = 1; CHECK(CbRushHeat() > 0.99f && g_n3kcEv == 2); b->evLeft = 0; CHECK(CbRushHeat() > 0.1f && CbRushHeat() < 0.2f); g_press = 0; CHECK(CbRushHeat() == 0); b->evOn = 0; CHECK(CbRushHeat() == 0 && !g_n3kcEv);   // the speed events
    // a whole fight: an attack of 90 frames, then 60 frames of nothing where he is held. In slow time the bar is clean within 0.3 s and stays clean, every attack of a wave shows heat
    N3RushCfg c; memset(&c, 0, sizeof c); c.size = (int)sizeof c; c.version = N3RUSH_VERSION; c.on = 1; c.basePct = 105; c.chancePct = 60; c.hpPct = 145; c.dmgPct = 150; c.recoveryPct = 35; c.cancelChancePct = 60;
    c.fastW = 100; c.fastPct = 135; c.fastMinMs = 1500; c.fastMaxMs = 3000; c.slowW = 55; c.slowPct = 70; c.slowMinMs = 1500; c.slowMaxMs = 3000; c.odW = 40; c.odPct = 160; c.odMinMs = 4000; c.odMaxMs = 6000; c.odCoolMs = 20000; c.enrageHpPct = 40;
    CHECK(N3RushSanitize(&c)); g_down = 0; g_ntg = 1; g_tg[0].hc = 1; int n[2] = {0, 0}, longs = 0, ran = 0, pend = 0, cleans = 0, opens = 0; double worst = 0;
    for (int seed = 1; seed <= 20; ++seed) {
        N3BeatReset(b, (uint32_t)seed); N3KcMove m; memset(&m, 0, sizeof m); uint64_t row = 1; int left = 60, on = 0; N3BeatAct a; memset(&a, 0, sizeof a); a.ok = 1; double since = 0, clean = -1;
        for (int t = 1000; t < 121000; t += 50) {
            if (!on && b->cd == N3CD_DUE && left-- <= 0) { on = 1; a.attack = 1; a.row = ++row; a.hit = 40; a.end = 55; }
            else if (on && b->frames > 90) { on = 0; a.attack = 0; a.row = 1; left = 3; }
            N3BeatStep(&c, b, (uint64_t)t, 100 - t / 1300, &a); g_press = (float)N3BeatPressure(b);
            const float h = CbRushHeat(); const double l = N3KcLook(h); ++n[h > 0];
            if (b->ranOn && pend) { --opens; --longs; ++ran; pend = 0; }                              // his string ran on before slow time was certain: no slow time, the bar stayed hot
            if (b->openBegan && b->why != N3BE_STAGGER) { ++opens; pend = 1; since = 0; clean = -1; if (b->openMs >= 550) ++longs; }
            for (int k = 0; k < 2; ++k) {
                const int any = N3KcStep(&m, l, 0.8, t + k * 25);
                if (KsSlowTime(b)) { if (!any && clean < 0) { pend = 0; clean = since; ++cleans; if (clean > worst) worst = clean; } if (clean >= 0) CHECK(!any); since += 25; }
            }
            if (!b->open && b->attacking && b->st.waves) CHECK(l >= 0.3);
            if (KsSlowTime(b)) CHECK(l == 0);
        }
        if (pend) { --opens; --longs; pend = 0; }                                                 // the made-up fight stopped just as an opening began
    }
    printf("made-up fights: %d ticks clean, %d with heat; %d openings, the bar clean in %d of them, after %.0f ms at the latest; %d more never became slow time\n", n[0], n[1], opens, cleans, worst, ran);
    CHECK(n[0] > 1000 && n[1] > n[0] && opens > 100 && cleans == opens && longs == opens && worst <= 300 && ran < 10);
    printf(g_bad ? "kistate_test: %d of %d FAILED\n" : "kistate_test: %d failed, %d checks: PASS\n", g_bad, g_n); return g_bad != 0;
}
