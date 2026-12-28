// The marks on the boss Ki bar (rush_mark.h, ki_creep_calc.h): green = the gap, never while he swings; purple = only a real cancel; both run out on time, then the colour of the speed event.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../rush_mark.h"
#include "../ki_creep_calc.h"
static N3RushBeat g_rush_bt; static float CbRushPressure(void) { return g_rush_bt.press; }
static double g_ms; static double RushMs(void) { return g_ms; }
static int g_ntg = 1; static struct { uint64_t hc, K; } g_tg[4] = {{1, 1}}; static int RushDown(uint64_t K) { (void)K; return 0; }
#include "../combat_kistate.h"
static int checks, fails;
#define CHECK(x) do { ++checks; if (!(x)) { if (++fails < 30) printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
static N3RushCfg Cfg(void) {
    N3RushCfg c; memset(&c, 0, sizeof c); c.size = (int)sizeof c; c.version = N3RUSH_VERSION; c.on = 1; c.hpPct = 100; c.dmgPct = 150; c.chancePct = 60; c.enrageAddPct = 25; c.enrageHpPct = 40; c.basePct = 103;
    c.fastW = 100; c.fastPct = 135; c.fastMinMs = 6000; c.fastMaxMs = 10000; c.slowW = 55; c.slowPct = 70; c.slowMinMs = 6000; c.slowMaxMs = 9000; c.odW = 40; c.odPct = 160; c.odMinMs = 4000; c.odMaxMs = 6000; c.odCoolMs = 32000;
    c.tempoSlowPct = 70; c.tempoSlowMs = 1200; c.tempoFastPct = 140; c.tempoFastMs = 2400; N3RushSanitize(&c); c.recoveryPct = 35; c.cancelChancePct = 35; return c;
}
typedef struct Mv { uint32_t id; int hit, end, rec, next; } Mv;
static const Mv kM[] = {{1, 49, 59, 140, 0}, {2, 33, 33, 95, 0}, {3, 48, 55, 142, 0}, {4, 81, 89, 114, 7}, {5, 55, 131, 260, 0}, {6, 0, 0, 90, 0}, {7, 16, 31, 41, 8}, {8, 19, 32, 136, 0}};
int main(void) {
    int greens = 0, purples = 0, cancels = 0, strings = 0, longer = 0, says[3] = {0}, noBlow = 0, normal = 0, retarget = 0, inTime = 0, aimed = 0; double sum[3] = {0}, off = 0; int offN = 0;
    for (uint32_t seed = 1; seed <= 40; ++seed) {
        const N3RushCfg c = Cfg(); N3RushBeat* const b = &g_rush_bt; N3BeatReset(b, seed); N3RushEvent e; memset(&e, 0, sizeof e); N3RushMark m; memset(&m, 0, sizeof m); static N3BeatMoves k; memset(&k, 0, sizeof k); srand(seed);
        const Mv* cur = 0; uint64_t row = 1, freeAt = 1500, began = 0, react = 0, down = 0; double fr = 0; int was = 0, locked = 0, planned = 0; double leftWas = 0; N3KcMove kc; memset(&kc, 0, sizeof kc);
        for (uint64_t t = 1000; t < 120000; t += 12) {
            int piece = 0, cancel = 0; if (cur) fr += 12 * b->pct * .0006;
            if (react && t >= react) { react = 0; ++row; freeAt = t + 200; } if (down && t >= down) { down = 0; ++row; freeAt = t + 300; }
            if (!react && !down && rand() % 900 == 0) { react = t + 500; cur = 0; ++row; } else if (!react && !down && rand() % 4000 == 0) { down = t + 3000; cur = 0; ++row; }
            if (cur && cur->id == 2 && fr >= 40 && e.linkOk && rand() % 12 == 0) { cur = &kM[2]; fr = 0; ++row; piece = 1; ++strings; }
            else if (cur && cur->next && fr >= cur->rec) { cur = &kM[cur->next - 1]; fr = 0; ++row; piece = 1; ++strings; }
            else if (cur && cur->end && !locked && b->lead == 1 && fr > cur->end + 1 && fr >= cur->rec * .35 && !b->keep && rand() % 6 == 0) { cancel = 1; ++cancels; ++row; fr = 0; if (rand() % 3) cur = &kM[rand() % 6]; else { cur = 0; freeAt = t + (uint64_t)(rand() % 900); } }   // early into another attack or into a step
            else if (cur && fr >= cur->rec) { cur = 0; ++row; freeAt = t + (uint64_t)(rand() % 500); }
            if (!cur && !react && !down && !cancel && t >= freeAt && !b->keep) { cur = &kM[rand() % 6]; fr = 0; ++row; }
            if (cur && fr == 0) locked = rand() % 3 != 0;
            N3BeatAct a; memset(&a, 0, sizeof a); a.ok = 1; a.row = row; a.react = react != 0; a.down = down != 0; if (cur) { a.attack = 1; a.hit = cur->hit; a.end = cur->end; a.rec = cur->rec; a.link = cur->next != 0; a.frame = fr; a.past = !cur->end ? 0 : fr >= cur->end ? 1 : -1; a.locked = locked; }
            N3BeatMove* mv = cur ? N3BeatMoveOf(&k, row, cur->id) : 0; if (mv) { mv->hit = cur->hit; mv->end = cur->end; }
            N3RushBeat b0 = *b; N3RushEvent e0 = e; const uint64_t gapWas = e.gapTill; N3EvStep(&c, b, &e, mv, &a, piece, 100 - (int)(t / 1300), t);
            N3EvStep(&c, &b0, &e0, mv, &a, piece, 100 - (int)(t / 1300), t); const N3RushBeat b1 = *b; N3MarkStep(&m, &c, b, &e, &a, cancel, t);
            { N3RushBeat x = *b; x.mark = b1.mark; x.markLeft = b1.markLeft; x.markRate = b1.markRate; CHECK(!memcmp(&x, &b1, sizeof x) && b->cd == b0.cd && b->pct == b0.pct && b->lead == b0.lead); }   // it only watches
            g_ms = (double)t; b->markAt = g_ms; const double evHeat = CbRushHeat(); const int on = N3KcStep(&kc, N3KcLook((float)evHeat), 0.8, g_ms); N3KcStop s[N3KC_STOPS]; const int n = N3KcStops(kc.p, kc.len, s);
            const int swings = cur && !(cur->end && fr >= cur->end);
            CHECK(!(m.kind == N3MK_GAP && swings)); if (a.down) CHECK(!m.kind && !g_n3kcMark);                       // never green while he swings; a Ki break is the game's own
            if (e.gapTill && e.gapTill != gapWas) { CHECK(m.kind == N3MK_GAP && m.begins == N3MK_GAP && m.left == 1); if (m.note[1].planned > e.gapMs + 13) ++longer; ++greens; normal += e.kind == N3EV_NORMAL; }
            if (m.begins == N3MK_CANCEL) { CHECK(cancel); ++purples; if (!cur || !cur->hit) { CHECK(m.note[2].planned == 600); if (!cur) ++noBlow; } else CHECK(abs(m.note[2].planned - (int)(cur->hit / (b->pct * .0006))) <= 1); }
            if (cancel && !react && !down) CHECK(m.begins == N3MK_CANCEL);
            if (m.kind) {                                                                                     // one colour from the start, the game's own bar behind, no wider than what is left
                CHECK(on && n >= 2 && b->mark == m.kind && m.left > 0 && m.left <= 1); for (int i = 0; i < n; ++i) CHECK(!memcmp(s[i].c, kN3KcMark[m.kind], sizeof s[i].c));
                CHECK(s[0].x == 0 && s[0].a == 1 && s[n - 1].x == 1); if (m.left < .99) CHECK(n >= 3 && fabs(s[1].x - m.left * kc.len) < 1e-6 && s[1].a == 1 && s[2].a == 0 && s[n - 1].a == 0);
                if (m.begins) { began = t; planned = m.note[m.kind].planned; } else { CHECK(m.left <= leftWas); if (m.t0 == t) ++retarget; } leftWas = m.left;
            } else if (was) {                                                                                 // over: the colour of the speed event is there at once
                const int len = (int)(t - began); sum[was] += len; if (len <= planned + 12 && len >= planned - 12) ++inTime;
                if (!a.down && b->evKind) CHECK(on && !memcmp(s[0].c, kN3KcEv[b->evKind], sizeof s[0].c)); else if (!a.down && !b->evKind) CHECK(!g_n3kcMark);
                if (was == N3MK_CANCEL && cur && cur->hit && !b->changed) { ++aimed; CHECK(fabs(fr - cur->hit) <= 2.6 || t - began >= 588); }   // purple is out as the first blow lands
                if (was == N3MK_GAP && cur && !b->changed) { const double stop = cur->rec * (locked || e.kind == N3EV_SLOW ? 1 : .35); CHECK(!b->keep && (fr >= stop - 2.6 || fr >= cur->end)); off += fabs((double)(t - began) - planned); ++offN; }
            }
            if (m.over) { ++says[m.over]; CHECK(m.said.shown >= 0 && m.said.shown <= 6000 && (m.said.blow < 0 || (m.said.next >= 0 && m.said.blow >= m.said.next))); }
            was = m.kind;
        }
    }
    printf("%d gaps after a last blow (none since 27 December), all green (%d at his normal speed, %d longer because he recovers longer), %.0f ms each; %d cancels, %d purple (%d into a step), %.0f ms each, %d ended at the blow; his string went on %d times: never purple; %d of all as long as planned, %d moved their end; lines %d / %d\n", greens, normal, longer, sum[1] / (greens ? greens : 1), cancels, purples, noBlow, sum[2] / purples, aimed, strings, inTime, retarget, says[1], says[2]);
    printf("a green that ran out was %.0f ms off its plan on average\n", off / (offN ? offN : 1)); CHECK(off / (offN ? offN : 1) < 20);
    CHECK(!greens && !normal && !longer && purples > 200 && noBlow > 30 && aimed > 50 && strings > 200); CHECK(says[1] > greens - 45 && says[2] > purples - 45);
    {   // the pause in the middle of an attack: green as long as he is held, gone when he goes on, at once when he is hit out of it
        const N3RushCfg c = Cfg(); int mids = 0, outs = 0; for (uint32_t s = 1; s <= 60; ++s) { N3RushBeat b; N3BeatReset(&b, s); N3RushEvent e; memset(&e, 0, sizeof e); N3RushMark m; memset(&m, 0, sizeof m); uint64_t row = 1, from = 0; double clk = 0; int planned = 0;
            for (uint64_t t = 1000; t < 40000; t += 12) { clk += 12 * b.pct * .0006; const int react = e.mid && s % 3 == 0 && t - e.midFrom > 300; if (clk > 230 || react) { clk = 0; ++row; }
                N3BeatAct a; memset(&a, 0, sizeof a); a.ok = 1; a.row = row; a.react = react; if (!react) { a.attack = 1; a.nw = 2; a.ws[0] = 50; a.we[0] = 60; a.ws[1] = 100; a.we[1] = 110; a.hit = 50; a.end = 110; a.rec = 200; a.clock = a.frame = clk; a.past = clk >= 110 ? 1 : -1; }
                const int was = e.mid; N3EvStep(&c, &b, &e, 0, &a, 0, 80, t); N3MarkStep(&m, &c, &b, &e, &a, 0, t); if (e.mid && !was) { ++mids; from = t; planned = e.gapMs; CHECK(m.begins == N3MK_GAP && m.note[N3MK_GAP].planned == planned); }
                if (was && !e.mid && !react) CHECK(!b.mark && abs((int)(t - from) - planned) <= 26);   // the green is as long as the pause, his way back up included
                if (e.mid && t < e.midTill) CHECK(b.mark == N3MK_GAP && b.markLeft > 0); if (e.mid && t >= e.midTill) CHECK(!b.mark && t - from <= (uint64_t)planned + 100); if (react) { ++outs; CHECK(!b.mark && !e.mid); } if (clk > 95 && clk < 110) CHECK(!b.mark); } }
        CHECK(mids > 200 && outs > 50); printf("in the middle: %d greens, %d of them ended by a hit\n", mids, outs); }
    {   // the look alone: straight, from the end of the fill to its start; said for one frame only
        N3KcStop s[N3KC_STOPS]; N3KcMove k; memset(&k, 0, sizeof k); double was = 2; N3KcEvent(3, 0); for (int i = 0; i < 40; ++i) N3KcStep(&k, 1, 0.6, i * 16.0);
        for (int i = 0; i <= 100; ++i) { N3KcMark(1 + i % 2, 1 - i / 100.0); N3KcStep(&k, 1, 0.6, 640 + i * 6.0); const int n = N3KcStops(k.p, k.len, s); if (i == 100) { CHECK(!memcmp(s[0].c, kN3KcEv[3], sizeof s[0].c)); break; } CHECK(n >= 2 && s[1].x <= was); was = s[1].x; }
        N3KcMark(1, .5); N3KcStep(&k, 1, .6, 2000); CHECK(g_n3kcMark == 1); N3KcStep(&k, 1, .6, 2010); CHECK(!g_n3kcMark); N3KcMark(7, 1); N3KcStep(&k, 1, .6, 2020); CHECK(!g_n3kcMark); N3KcMark(1, 1); N3KcStep(&k, 0, .6, 2030); CHECK(N3KcStops(0, .6, s) == 2);
        N3KcEvent(0, 0); N3KcStep(&k, 0, .6, 2040);
        g_rush_bt.mark = 1; g_rush_bt.markLeft = .5f; g_rush_bt.markRate = .001f; g_rush_bt.press = .15f; g_rush_bt.evOn = 1; g_rush_bt.evKind = 0; g_rush_bt.markAt = 5000; g_ms = 5020; CHECK(CbRushHeat() == 0 && g_n3kcSaid == 1 && fabs(g_n3kcSaidLeft - .48) < 1e-4);
        g_ms = 9000; CbRushHeat(); CHECK(fabs(g_n3kcSaidLeft - .46) < 1e-4); g_tg[0].hc = 0; CbRushHeat(); CHECK(!g_n3kcSaid); }
    printf("rush_mark_test: %d checks, %d failed\n", checks, fails); return fails ? 1 : 0;
}
