// The boss's speed in long events (rush_event.h): lengths, steps between them, the change only between two attacks, the pauses, never the same attack three times in a row.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "../rush_event.h"
#include "../ki_creep_calc.h"
static int checks, fails;
#define CHECK(x) do { ++checks; if (!(x)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
static int Short(int k) { return k < 800; }
// Boss Rush's BuildRushCfg values: 2 = the t13 feel (Veteran now), 3 = Demon, 4 = Nightmare; 0, 1 = below it, on the regular rules (the real ones: bossrush/tests/boss_rush_test.cpp)
static N3RushCfg Tier(int t) {
    static const int k[5][11] = {{20, 8, 33, 111, 18, 90, 13, 120, 100, 20, 12000}, {40, 16, 66, 123, 36, 80, 26, 140, 100, 40, 8000}, {60, 25, 100, 135, 55, 70, 40, 160, 100, 100, 3500},
                                 {70, 35, 100, 140, 50, 75, 45, 165, 100, 100, 2750}, {85, 50, 100, 145, 45, 80, 50, 171, 100, 100, 2000}};
    N3RushCfg c; memset(&c, 0, sizeof c);
    c.size = (int)sizeof c; c.version = N3RUSH_VERSION; c.on = 1; c.hpPct = 100; c.dmgPct = 100; c.recoveryPct = 100;
    c.chancePct = k[t][0]; c.enrageAddPct = k[t][1]; c.enrageHpPct = 40; c.basePct = k[t][8];
    c.fastW = k[t][2]; c.fastPct = k[t][3]; c.fastMinMs = 6000; c.fastMaxMs = 10000; c.slowW = k[t][4]; c.slowPct = k[t][5]; c.slowMinMs = 6000; c.slowMaxMs = 9000;
    c.odW = k[t][6]; c.odPct = k[t][7]; c.odMinMs = 4000; c.odMaxMs = 6000; c.odCoolMs = 32000;
    c.tempoSlowPct = 70; c.tempoSlowMs = 1200; c.tempoFastPct = 140; c.tempoFastMs = 2400;
    N3RushSanitize(&c); c.cancelChancePct = k[t][9]; c.cancelCdMs = k[t][10]; return c;
}
typedef struct Mv { uint32_t id; int hit, end, rec, next; } Mv;
static const Mv kM[] = {{1, 49, 59, 140, 0}, {2, 33, 33, 95, 0}, {3, 48, 55, 142, 0}, {4, 81, 89, 114, 7}, {5, 55, 131, 260, 0}, {6, 110, 150, 300, 0}, {7, 16, 31, 41, 8}, {8, 19, 32, 136, 0}};
int main(void) {
    double share[4] = {0}, all = 0, att[4] = {0}, len[4] = {0}; int cls[3] = {0}, cN = 0, cLast = -1, opens = 0, tight = 0; double openMin = 1e9; int n[4] = {0}, gaps = 0, waits = 0, change = 0, first[4] = {0}, gapNum = 0, links = 0, goesOn = 0; double gapSum = 0;
    for (uint32_t seed = 1; seed <= 200; ++seed) {   // 1 .. 60 the t13 feel, .. 80 below it, .. 200 the two tiers above it (their numbers: the table at the end)
        const N3RushCfg c = Tier(seed <= 60 ? 2 : seed <= 80 ? seed & 1 : 3 + (seed & 1)); const int wild = seed <= 60 || seed > 80, t13 = seed <= 80; N3RushBeat b; N3BeatReset(&b, seed); N3RushEvent e; memset(&e, 0, sizeof e); static N3BeatMoves k; memset(&k, 0, sizeof k); srand(seed);
        const Mv* cur = 0; uint64_t row = 1, freeAt = 1500, beganAt = 0; double fr = 0; uint32_t last = 0; int same = 0, was = 0, bans = 0, runs = 0, lastKind = -1; uint64_t openAt = 0, gapEnd = 0, gapWas = 0, headRow = 0, rowAtGap = 0;
        for (uint64_t t = 1000; t < 120000; t += 12) {
            int piece = 0; const int pctWas = b.pct; if (cur) fr += 12 * b.pct * .0006;
            if (cur && cur->id == 2 && fr >= 40 && e.linkOk && rand() % 12 == 0 && !(e.floorAt > t && N3EvTooSoon((double)(e.floorAt - t), kM[2].hit, N3EvTopRate(&c)))) { cur = &kM[2]; fr = 0; ++row; piece = 1; ++links; if (gapEnd && t - gapEnd < 400) ++goesOn; }   // his own string by a choice
            else if (cur && cur->next && fr >= cur->rec) { cur = &kM[cur->next - 1]; fr = 0; ++row; piece = 1; }
            else if (cur && fr >= cur->rec) { cur = 0; ++row; freeAt = t + (uint64_t)(rand() % 900); runs = 0; }
            if (!cur && e.after) freeAt = t;                                      // his wait runs out after a pause
            if (!cur && t >= freeAt && !b.keep) { const Mv* m = &kM[rand() % (seed % 3 ? 7 : 2)]; if (e.floorAt > t && N3EvTooSoon((double)(e.floorAt - t), m->hit, N3EvTopRate(&c))) { ++tight; m = 0; } else if (N3EvBanned(&e, m->id)) { ++bans; m = &kM[(m->id) % 6]; if (e.floorAt > t && N3EvTooSoon((double)(e.floorAt - t), m->hit, N3EvTopRate(&c))) m = 0; } if (m) { cur = m; fr = 0; ++row; same = m->id == last ? same + 1 : 1; last = m->id; CHECK(same <= 2); runs = 1; } }
            N3BeatAct a; memset(&a, 0, sizeof a); a.ok = 1; a.row = row; if (cur) { a.attack = 1; a.hit = cur->hit; a.end = cur->end; a.rec = cur->rec; a.link = cur->next != 0; a.frame = fr; a.past = fr >= cur->end ? 1 : -1; a.locked = rand() % 3 != 0; }
            N3BeatMove* mv = cur ? N3BeatMoveOf(&k, row, cur->id) : 0; if (mv) { mv->hit = cur->hit; mv->end = cur->end; }
            const int hp = 100 - (int)(t / 1300), kind = e.kind, inited = e.inited, pct = N3EvStep(&c, &b, &e, mv, &a, piece, hp, t);
            CHECK(pct == N3EvPct(&c, e.kind)); CHECK(b.keep == b.hole); CHECK(!b.keep || (b.cd == N3CD_HOLD && !b.lead)); CHECK(e.kind != N3EV_SLOW || !b.lead); CHECK(b.evLeft >= 0 && b.evLeft <= 1);
            if (e.began) {
                ++change; CHECK(!cur || fr == 0); CHECK(!wild || abs(pct - pctWas) >= 28 && pct <= 168); CHECK(kind != e.kind); len[kind] += e.wasMs; CHECK(e.wasMs <= (kind ? wild ? 13000 : 12000 : 5000) + 6500); CHECK(e.wasMs >= (kind ? wild ? 6000 : 7000 : 2000)); CHECK(!(kind == N3EV_SLOW && lastKind == N3EV_SLOW)); lastKind = kind; }
            else if (inited) CHECK(pct == pctWas || !inited);
            if (e.gapTill && e.gapTill != gapWas) { CHECK(wild ? e.gapMs >= 600 && e.gapMs <= 1500 : e.gapMs >= 450 && e.gapMs <= 900); openAt = t; if (wild) { const int k = Short(e.gapMs) ? 0 : e.gapMs < 1100 ? 1 : 2; cN = k == cLast ? cN + 1 : 1; cLast = k; if (t13) ++cls[k]; } if (t13) { gapSum += e.gapMs; ++gapNum; } CHECK(headRow != rowAtGap); rowAtGap = headRow; CHECK(!cur || fr >= cur->end); CHECK(!b.keep || !e.linkOk); if (e.kind == N3EV_VERY) CHECK(e.gapMs <= (wild ? 1100 : 600)); } if (gapWas && !e.gapTill) gapEnd = t; CHECK(!e.armed || (!e.linkOk && !b.lead)); gapWas = e.gapTill; if (b.changed) headRow = row; if (openAt && cur && !b.changed && cur->hit && fr >= cur->hit && t > openAt && headRow != rowAtGap) { const double o = (double)(t - openAt); if (o < openMin) openMin = o; CHECK(o >= 980); ++opens; openAt = 0; }
            if (b.keep && !was) { gaps += t13; beganAt = t; } if (!b.keep && was) { CHECK(t - beganAt <= (wild ? 1524 : 924)); ++waits; } was = b.keep; (void)runs;
        }
        CHECK(e.n[1] && e.n[2] && e.n[3]); cN = 0; cLast = -1; if (wild && t13) for (int i = 0; i < 4; ++i) { share[i] += e.ms[i]; all += e.ms[i]; att[i] += e.att[i]; n[i] += e.n[i]; } (void)bans; (void)first;
    }
    printf("share of the time: normal %.0f %%, slower %.0f %%, faster %.0f %%, a lot faster %.0f %%; mean length %.1f / %.1f / %.1f / %.1f s; attacks in 10 s %.1f / %.1f / %.1f / %.1f; %d pauses, %d changes\n", 100 * share[0] / all, 100 * share[1] / all, 100 * share[2] / all, 100 * share[3] / all,
           share[0] / n[0] / 1000, share[1] / n[1] / 1000, share[2] / n[2] / 1000, share[3] / n[3] / 1000, att[0] * 1e4 / share[0], att[1] * 1e4 / share[1], att[2] * 1e4 / share[2], att[3] * 1e4 / share[3], gaps, change);
    printf("gaps in 10 s %.2f, %.0f ms each, %.1f %% of the time; his string went on by a choice %d times, %d of them right after a pause\n", gapNum * 1e4 / all, gapSum / gapNum, 100 * gapSum / all, links, goesOn); CHECK(gapNum * 1e4 / all > 1.0 && goesOn > 5);
    CHECK(gaps > 200 && waits > 200); for (int i = 1; i < 4; ++i) CHECK(share[i] / all > 0.18); CHECK(share[0] / all < 0.15);
    { const N3RushCfg c = Tier(2); printf("speeds %d %d %d %d\n", N3EvPct(&c, 0), N3EvPct(&c, 1), N3EvPct(&c, 2), N3EvPct(&c, 3)); CHECK(N3EvPct(&c, 1) == 88 && N3EvPct(&c, 2) == 128 && N3EvPct(&c, 3) == 158);
      for (int t = 0; t < 2; ++t) { const N3RushCfg x = Tier(t), y = Tier(t + 1); printf("tier %d: %d %d %d\n", t, N3EvPct(&x, 1), N3EvPct(&x, 2), N3EvPct(&x, 3)); CHECK(N3EvPct(&x, 1) > N3EvPct(&y, 1) && N3EvPct(&x, 2) < N3EvPct(&y, 2) && N3EvPct(&x, 3) < N3EvPct(&y, 3)); }
      for (int kd = 0; kd < 4; ++kd) for (int bl = 1; bl < 9; ++bl) for (int hv = 0; hv < 2; ++hv) { const int g = N3EvGap(kd, bl, hv ? 90 : 40), want = hv || bl >= (kd == N3EV_VERY ? 3 : 2); CHECK(want ? g >= 450 && g <= (kd == N3EV_VERY ? 600 : 900) : !g); CHECK(bl == 1 || g >= N3EvGap(kd, bl - 1, hv ? 90 : 40)); } }
    {   // the bar: one colour per event, shorter as it runs out, a soft beat; nothing at his normal speed
        N3KcStop s[N3KC_STOPS]; for (int ev = 1; ev < 4; ++ev) { double was = 2; for (double left = 1; left >= 0.18; left -= 0.1) { N3KcEvent(ev, 0); const int n1 = N3KcStops(N3KcLook(left), 1, s); CHECK(n1 > 0); for (int i = 0; i < n1; ++i) CHECK(!memcmp(s[i].c, kN3KcEv[ev], sizeof s[i].c)); const double shown = 1 - s[0].x; CHECK(shown <= was + 1e-9); was = shown; } CHECK(was < 0.5);
            double lo = 2, hi = 0; for (int ms = 0; ms < 3000; ms += 10) { N3KcEvent(ev, ms); N3KcStops(1, 1, s); if (s[0].a < lo) lo = s[0].a; if (s[0].a > hi) hi = s[0].a; } CHECK(lo > 0.6 && hi <= 1 && hi - lo > 0.2 && kN3KcHz[ev] < 3); }
        N3KcEvent(0, 0); CHECK(N3KcLook(0) == 0); }
    printf("pauses: %d short, %d middle, %d long (%.0f / %.0f / %.0f %%); %d real openings, the shortest %.0f ms, an attack held back for it %d times\n", cls[0], cls[1], cls[2], 100. * cls[0] / (cls[0] + cls[1] + cls[2]), 100. * cls[1] / (cls[0] + cls[1] + cls[2]), 100. * cls[2] / (cls[0] + cls[1] + cls[2]), opens, openMin, tight);
    CHECK(opens > 300 && openMin >= 980 && tight > 3); { const double q = cls[0] + cls[1] + cls[2]; CHECK(fabs(cls[0] / q - .6) < .06 && fabs(cls[2] / q - .1) < .05); }
    for (int fast = 0; fast < 2; ++fast) { const N3RushCfg c = Tier(2); N3RushBeat b; N3BeatReset(&b, 7); N3RushEvent e; memset(&e, 0, sizeof e); e.kind = fast ? N3EV_VERY : N3EV_FAST; int run = 0, was = -1; for (int i = 0; i < 20000; ++i) { const int g = N3EvPause(&c, &b, &e); run = e.cls == was ? run + 1 : 1; was = e.cls; CHECK(run <= 2 && g >= 600 && g <= (fast ? 1100 : 1500)); } }
    {   // the order after the first round is chance, never the same one twice, slower as often as the others
        const N3RushCfg c = Tier(2); int n[4] = {0}, next[4][4] = {{0}}; for (uint32_t s = 1; s <= 200; ++s) { N3RushBeat b; N3BeatReset(&b, s); N3RushEvent e; memset(&e, 0, sizeof e); int was = -1; for (int i = 0; i < 40; ++i) { N3EvNext(&c, &b, &e, 80, 1000); e.inited = 1; CHECK(e.kind != was); CHECK(!(was == 0 && e.kind == 1) && !(was == 1 && e.kind == 0)); if (i < 4) CHECK(e.kind == "\0\2\1\3"[i]); else { ++n[e.kind]; ++next[was][e.kind]; } if (e.kind) CHECK(e.until - 1000 >= 6000 && e.until - 1000 <= 13000); was = e.kind; } }
        printf("order: %d slower, %d faster, %d a lot faster, %d normal; after slower comes faster %d, a lot faster %d\n", n[1], n[2], n[3], n[0], next[1][2], next[1][3]); CHECK(abs(n[1] - n[2]) < n[1] / 5 && abs(n[1] - n[3]) < n[1] / 5 && n[0] < n[1]); }
    {   // the first round of each fight: calm in all three tiers, the highest speed last and never before 15 s; the same again after a restart (the glue clears the event). Pauses: one range for all three tiers
        static const char* const want[3] = {"\0\2\1\3", "\0\2\1\3", "\0\2\1\3"}; static const int len[3] = {4, 4, 4};
        for (int tier = 0; tier < 3; ++tier) { const N3RushCfg c = Tier(2 + tier); N3RushBeat b; N3BeatReset(&b, 5); int lo = 1 << 30, hi = 0;
            for (int f = 0; f < 200; ++f) { N3RushEvent e; memset(&e, 0, sizeof e); uint64_t t = 1000; for (int i = 0; i < len[tier]; ++i) { if (i) t = e.until; N3EvNext(&c, &b, &e, 100, t); e.inited = 1; CHECK(e.kind == want[tier][i] && !e.wild); if (e.kind == N3EV_VERY) CHECK(t - 1000 >= 15000); } N3EvNext(&c, &b, &e, 100, e.until); CHECK(e.wild);
                memset(&e, 0, sizeof e); N3BeatAct a; memset(&a, 0, sizeof a); a.ok = 1; a.row = 1; N3EvStep(&c, &b, &e, 0, &a, 0, 100, 1000); if (e.next < lo) lo = e.next; if (e.next > hi) hi = e.next; }
            CHECK(lo >= 1200 && lo < 1300 && hi <= 3200 && hi > 3100); } }
    {   // a Ki break or a burst counter in every event: at once normal speed, nothing held, a clean bar; a new event when he is up
        const N3RushCfg c = Tier(2); int kinds = 0, inGap = 0;
        for (uint32_t s = 1; s <= 120; ++s) { N3RushBeat b; N3BeatReset(&b, s); N3RushEvent e; memset(&e, 0, sizeof e); const uint64_t at = 6000 + s * 400; int k = 0; uint64_t row = 1; double fr = 0;
            for (uint64_t t = 1000; t < at + 8000; t += 12) { N3BeatAct a; memset(&a, 0, sizeof a); a.ok = 1; fr += 12 * b.pct * .0006; if (fr > 120 && t < at) { fr = 0; ++row; }
                const int brk = t >= at && t < at + 2500, up = t >= at + 2500 && t < at + 4000; if (t == at + (12 - (at - 1000) % 12) % 12) { k = e.kind; kinds |= 1 << k; inGap += b.keep; }
                a.row = brk ? 90000 : up ? 90001 : row; if (!brk && !up) { a.attack = 1; a.hit = 40; a.end = 55; a.rec = 118; a.past = fr >= 55 ? 1 : -1; } a.broke = brk && s & 1; a.down = brk && !(s & 1); a.react = brk; a.rising = up;
                const int p = N3EvStep(&c, &b, &e, 0, &a, 0, 60, t); if (brk || up) CHECK(p == 100 && !b.keep && !b.evKind && e.linkOk && !e.floorAt && !b.lead && b.cd == N3CD_FREE && !e.gapTill && !e.began); if (t > at + 4020 && t < at + 4040) { CHECK(!e.broke && e.kind != k); } }
        }
        CHECK(kinds == 15 && inGap > 5); printf("reactions: a break in every event, %d of them in a pause\n", inGap); }
    {   // whole fights of the three tiers: a real cancel about every 8 to 10 / 6 to 8 / 4.5 to 6.5 s of his attacking, two in a row only above t13 and never three (a string is one), never out of a gap, the slow event or
        // before the last blow; the higher the tier the more of the highest speed, under 40 % health more so; the pauses are the same, and no less green in a minute; his next blow never sooner than 1 s after a pause began
        static const double lo[3] = {8, 6, 4.5}, hi[3] = {10, 8, 6.5}; double very[3][2], slow[3][2], norm[3][2], pausesIn10[3], every[3], green[3], greenLow[3];
        for (int tier = 0; tier < 3; ++tier) {
            const N3RushCfg c = Tier(2 + tier); int n = 0, pairs = 0, late = 0, lateGone = 0, gapN = 0, cl[3] = {0}, greenMs = 0; double rest = 0, busy = 0, shortest = 1e9, longest = 0, ms[2][4] = {{0}}, all[2] = {0}, allW[2] = {0}, greenH[2] = {0}, gapMs = 0, open = 1e9;
            for (uint32_t seed = 1; seed <= 120; ++seed) {
                N3RushBeat b; N3BeatReset(&b, seed); N3RushEvent e; memset(&e, 0, sizeof e); N3Cancels g; memset(&g, 0, sizeof g); srand(seed);
                const Mv* cur = 0; uint64_t row = 1, freeAt = 1500, lastAt = 0, gapWas = 0, openAt = 0, downAt = 60000 + seed * 100; double fr = 0, since = 0; int locked = 0, was = 0, lateNow = 0;
                for (uint64_t t = 1000; t < 180000; t += 12) {
                    int piece = 0, begun = 0; const int hp = 100 - (int)(t / 1800), down = t >= downAt && t < downAt + 2800; if (down) { cur = 0; freeAt = t; ++row; openAt = 0; was = 0; }
                    if (cur) { fr += 12 * b.pct * .0006; busy += 12; since += 12; }
                    const double from = cur ? cur->rec * .35 > cur->end + 1 ? cur->rec * .35 : cur->end + 1 : 0;
                    const Mv* const m = &kM[rand() % 7]; const int soon = e.floorAt > t && N3EvTooSoon((double)(e.floorAt - t), m->hit, N3EvTopRate(&c));   // asked again a moment later
                    if (cur && cur->next && fr >= cur->rec) { N3CancelEnd(&g, 0, 1, c.cancelCdMs, N3EvTwice(&c), (uint32_t)rand() * 32768u + (uint32_t)rand(), t); cur = &kM[cur->next - 1]; fr = 0; ++row; piece = begun = 1; }
                    else if (cur && !cur->next && b.lead == 1 && !b.keep && fr >= from && fr < cur->rec && rand() % 20 == 0 && !soon) {   // the early decide frame: his mind takes a moment
                        CHECK(!locked && was < (tier ? 2 : 1) && e.kind != N3EV_SLOW && fr >= cur->end && (!lastAt || was || t - lastAt >= (uint64_t)c.cancelCdMs)); ++n; pairs += was == 1; lateGone += lateNow; if (lastAt) { if (since < shortest) shortest = since; if (since > longest) longest = since; } since = 0; if (!was) lastAt = t; ++was;
                        N3CancelEnd(&g, 1, 0, c.cancelCdMs, N3EvTwice(&c), (uint32_t)rand() * 32768u + (uint32_t)rand(), t); cur = m; fr = 0; ++row; begun = 1; }
                    else if (cur && fr >= cur->rec) { N3CancelEnd(&g, 0, 0, c.cancelCdMs, N3EvTwice(&c), (uint32_t)rand() * 32768u + (uint32_t)rand(), t); was = 0; cur = 0; ++row; freeAt = t + (uint64_t)(rand() % 900); }
                    if (!cur && !down && (t >= freeAt || e.after) && !b.keep && !soon) { cur = m; fr = 0; ++row; begun = 1; }
                    if (begun) { locked = !N3CancelMay(&g, c.cancelChancePct, (uint32_t)rand(), t); lateNow = 0; }
                    else if (cur && N3CancelLate(&g, locked, fr, cur->end, t)) { CHECK(!was && fr < cur->end); locked = 0; lateNow = 1; ++late; }
                    N3BeatAct a; memset(&a, 0, sizeof a); a.ok = 1; a.row = row; a.down = a.broke = a.react = down; if (cur) { a.attack = 1; a.hit = cur->hit; a.end = cur->end; a.rec = cur->rec; a.link = cur->next != 0; a.frame = fr; a.past = fr >= cur->end ? 1 : -1; a.locked = locked; }
                    const int p = N3EvStep(&c, &b, &e, 0, &a, piece, hp, t); CHECK(p <= 168); if (!down && (!cur || fr >= cur->end)) rest += 12; if (b.keep) { greenMs += 12; greenH[hp < 40] += 12; } if (!down) { all[hp < 40] += 12; if (e.wild) { ms[hp < 40][e.kind] += 12; allW[hp < 40] += 12; } }
                    if (e.gapTill && e.gapTill != gapWas) { ++gapN; gapMs += e.gapMs; const int k = Short(e.gapMs) ? 0 : e.gapMs < 1100 ? 1 : 2; ++cl[k]; openAt = t; } gapWas = e.gapTill;
                    if (openAt && cur && t > openAt && cur->hit && fr >= cur->hit && fr < cur->hit + 12 * b.pct * .0006 + .01) { const double o = (double)(t - openAt); if (fr - 12 * b.pct * .0006 < cur->hit && !(a.past > 0 && !begun && o < 13)) { if (o < open) open = o; openAt = 0; } }
                }
            }
            for (int h = 0; h < 2; ++h) { very[tier][h] = 100 * ms[h][3] / allW[h]; slow[tier][h] = 100 * ms[h][1] / allW[h]; norm[tier][h] = 100 * ms[h][0] / allW[h]; }
            green[tier] = greenMs * .06 / (all[0] + all[1]) * 1; greenLow[tier] = greenH[1] * .06 / all[1]; pausesIn10[tier] = gapN * 1e4 / (all[0] + all[1]); every[tier] = busy / 1000 / n;
            printf("tier %s: speeds %d / %d / %d; after the first round a lot faster %.0f %% (under 40 %% health %.0f), slower %.0f (%.0f), normal %.0f (%.0f); green %.2f s a minute (%.2f), his blows over and nothing new begun %.1f s a minute, a pause %.2f in 10 s, %.0f ms each (%d / %d / %d %% short / middle / long), next blow after %.0f ms at the least; a cancel in %.1f s of attacking (%.1f to %.1f), %d let go in the middle, %d of those left early\n",
                tier == 0 ? "t13" : tier == 1 ? "+1" : "+2", N3EvPct(&c, 1), N3EvPct(&c, 2), N3EvPct(&c, 3), very[tier][0], very[tier][1], slow[tier][0], slow[tier][1], norm[tier][0], norm[tier][1], green[tier] * 1000, greenLow[tier] * 1000, rest * 60 / (all[0] + all[1]), pausesIn10[tier], gapMs / gapN, 100 * cl[0] / gapN, 100 * cl[1] / gapN, 100 * cl[2] / gapN, open, every[tier], shortest / 1000, longest / 1000, late, lateGone);
            printf("  two cancels in a row: %d of %d\n", pairs, n); CHECK(tier ? pairs * 100 > n * 3 * tier && pairs * 100 < n * 11 * tier : !pairs); CHECK(every[tier] >= lo[tier] && every[tier] <= hi[tier]); CHECK(lateGone > 20 && open >= 980); CHECK(cl[2] > 10);
        }
        { const N3RushCfg d = Tier(3), x = Tier(4); CHECK(N3EvPct(&d, 1) == 90 && N3EvPct(&d, 2) == 132 && N3EvPct(&d, 3) == 163 && N3EvPct(&x, 1) == 92 && N3EvPct(&x, 2) == 136 && N3EvPct(&x, 3) == 168);
          CHECK(N3EvBy(&d, 100, 80, 45) == 80 && N3EvBy(&x, 100, 80, 45) == 45 && !N3EvRage(&d, 40) && N3EvRage(&d, 39) == 10 && N3EvRage(&x, 39) == 25 && !N3EvRage(&x, -1)); const N3RushCfg v = Tier(2); CHECK(N3EvBy(&v, 100, 80, 45) == 100 && !N3EvRage(&v, 10)); }
        for (int i = 1; i < 3; ++i) CHECK(very[i][0] > very[0][0] && very[i][1] > very[i - 1][1] + 2 && slow[i][0] < slow[i - 1][0] && green[i] >= green[0] * (i == 1 ? .98 : 1) && greenLow[i] >= greenLow[0] * (i == 1 ? .98 : 1) && every[i] < every[i - 1]);
        CHECK(very[1][1] > very[1][0] + 1 && very[2][1] > very[2][0] + 3 && norm[2][1] < norm[2][0] - 2);
        CHECK(!N3CancelLate(&(N3Cancels){0, 1, 0}, 1, 10, 50, 9) && !N3CancelLate(&(N3Cancels){10, 0, 0}, 1, 10, 50, 9) && !N3CancelLate(&(N3Cancels){0, 0, 0}, 1, 50, 50, 9) && !N3CancelLate(&(N3Cancels){0, 0, 0}, 1, 10, 0, 9) && N3CancelLate(&(N3Cancels){9, 0, 0}, 1, 10, 50, 9));
        CHECK(N3CancelReal(0, 0x4E4E) && N3CancelReal(0, 0x3FB) && N3CancelReal(0, 0x3FD) && !N3CancelReal(1, 0x4E4E) && !N3CancelReal(1, 0x3FD) && !N3CancelReal(0, 0x3F1) && !N3CancelReal(0, 2) && !N3CancelReal(0, 0) && !N3CancelReal(0, 0x18D1));   // t11, t12: 4EA9 > 3F1, 4E93 > 0, 4E7C > 18D1
        N3Cancels g = {0, 0, 0}; N3CancelEnd(&g, 1, 0, 3500, 0, 0, 1000); N3CancelEnd(&g, 0, 1, 3500, 0, 0, 9000); CHECK(!N3CancelMay(&g, 100, 0, 99000)); N3CancelEnd(&g, 0, 0, 3500, 0, 0, 9000); CHECK(!N3CancelMay(&g, 100, 0, 4499) && N3CancelMay(&g, 100, 0, 4500));
        CHECK(!N3CancelMay(&g, 35, 35, 99000) && !N3CancelLate(&g, 1, 10, 50, 99000) && N3CancelMay(&g, 35, 34, 99000) && N3CancelLate(&g, 1, 10, 50, 99000) && !N3CancelMay(&g, 0, 0, 99000)); N3CancelEnd(&g, 1, 0, 0, 0, 0, 1000); CHECK(g.till == 1000 + N3CX_MIN); }   // a lost roll holds for the whole attack; Custom cannot take the wait away
    for (int tier = 0; tier < 3; ++tier) {   // the pause in the middle of an attack of several blows: right after a blow's hit frames with another one to come, nearly still, eased, then on at the same speed; every place by chance
        static const short w[4][3][2] = {{{52, 63}, {93, 101}, {128, 140}}, {{96, 107}, {143, 158}}, {{88, 96}, {104, 110}}, {{40, 50}}}; static const int nb[4] = {3, 2, 2, 1};
        const N3RushCfg c = Tier(2 + tier); int at[4][3] = {{0}}, runs[4] = {0}, mids = 0, ends = 0, chance = 0, inWin = 0, twoIn = 0, hitOut = 0, blocked = 0; double soonest = 1e9, dtSum = 0;
        for (uint32_t seed = 1; seed <= 150; ++seed) { N3RushBeat b; N3BeatReset(&b, seed); N3RushEvent e; memset(&e, 0, sizeof e); srand(seed); int m = 0, n = 0, before = 100; uint64_t row = 1, openAt = 0; double clk = 0; const double fast = seed % 2 ? 1 : 2; const int no = seed % 10 == 0;
            for (uint64_t t = 1000, dt = 12; t < 60000; t += dt) { dt = 8 + (uint64_t)(rand() % 9); clk += (double)dt * b.pct * .0006 * fast; int react = 0;
                if (e.mid && rand() % 400 == 0) react = 1; if (clk > 260 || react) { twoIn += n > 1; n = 0; m = rand() % 4; ++runs[m]; clk = 0; ++row; openAt = 0; }
                N3BeatAct a; memset(&a, 0, sizeof a); a.ok = 1; a.row = react ? 1u << 30 : row; a.react = react; if (!react) { a.attack = 1; a.nw = nb[m]; for (int k = 0; k < nb[m]; ++k) { a.ws[k] = w[m][k][0]; a.we[k] = w[m][k][1]; } a.hit = (int)(a.ws[0] / fast); a.end = (int)(a.we[a.nw - 1] / fast); a.rec = (int)(240 / fast); a.clock = clk; a.past = clk >= a.we[a.nw - 1] ? 1 : -1; a.noMid = no; }
                const int was = e.mid, gaps = e.gaps; const double acc = e.acc + dt; const int next = e.next, p = N3EvStep(&c, &b, &e, 0, &a, 0, 80, t); int in = 0; for (int k = 0; k < a.nw; ++k) in |= clk >= a.ws[k] && clk < a.we[k];
                if (react) { hitOut += was; CHECK(!e.mid && !e.gapTill && !b.keep && p >= 88); clk = 999; continue; }
                if (e.mid && !was) { ++mids; ++n; ++at[m][e.midBlow - 1]; CHECK(!no && !in && e.midBlow < a.nw && clk > a.we[e.midBlow - 1] && clk < a.we[e.midBlow - 1] + 8 && a.ws[e.midBlow] - clk >= N3EV_MID_ROOM && m != 2 && m != 3 && !b.lead && b.keep && !e.linkOk); chance += acc < next; openAt = t; before = e.pct; CHECK(e.midTill - t >= 600 && e.midTill - t <= 1500); }
                else if (e.gapTill && e.gaps > gaps) { ++ends; CHECK(m >= 2 || no); }
                if (e.mid) { inWin += in; CHECK(p <= before && p >= N3EV_MID_PCT); if (t > e.midFrom + N3EV_MID_IN && t < e.midTill) CHECK(p == N3EV_MID_PCT && b.keep); CHECK(N3EvMidPlace(&a)); }
                else { if (was) { CHECK(p == before && e.midMoved > 0 && e.midMoved < 20); dtSum += e.midMoved; } CHECK(e.began || p == e.pct); }
                if (openAt && !e.mid && e.midBlow < a.nw && clk >= a.ws[e.midBlow]) { if (t - openAt < soonest) soonest = (double)(t - openAt); openAt = 0; }
                blocked += no && e.mid; }
        }
        printf("middle, tier %d: %d pauses (%d by a blow's own chance), three blows: %d after the first, %d after the second in %d; two blows: %d in %d; %d after the end of an attack; two in one attack %d; hit out of it %d; next blow after %.0f ms at the least; his clock moves %.1f frames\n", tier, mids, chance, at[0][0], at[0][1], runs[0], at[1][0], runs[1], ends, twoIn, hitOut, soonest, dtSum / mids);
        CHECK(!inWin && !blocked && soonest >= 980 && chance > mids / 10 && hitOut > 5 && ends > 50 && !at[2][0] && !at[3][0]); for (int k = 0; k < 2; ++k) CHECK(at[0][k] > runs[0] / 10 && at[0][k] < runs[0] * 3 / 4); CHECK(at[1][0] < runs[1] * 9 / 10); }
    {   // two in a row: never on Veteran, the second one at once, never a third, the whole wait after them
        const N3RushCfg v = Tier(2), d = Tier(3), x = Tier(4); CHECK(!N3EvTwice(&v) && N3EvTwice(&d) == 10 && N3EvTwice(&x) == 20); N3Cancels q; memset(&q, 0, sizeof q);
        N3CancelEnd(&q, 1, 0, 2000, 100, 0, 1000); CHECK(N3CancelMay(&q, 100, 0, 1000)); N3CancelEnd(&q, 1, 0, 2000, 100, 0, 1500); CHECK(!N3CancelMay(&q, 100, 0, 99000)); N3CancelEnd(&q, 0, 0, 2000, 100, 0, 2000); CHECK(!N3CancelMay(&q, 100, 0, 3499) && N3CancelMay(&q, 100, 0, 3500));
        memset(&q, 0, sizeof q); N3CancelEnd(&q, 1, 0, 2000, 100, 0, 1000); N3CancelEnd(&q, 0, 1, 2000, 100, 0, 1200); CHECK(N3CancelMay(&q, 100, 0, 1200)); N3CancelEnd(&q, 0, 0, 2000, 100, 0, 1500); CHECK(!N3CancelMay(&q, 100, 0, 2999) && N3CancelMay(&q, 100, 0, 3000)); }
    for (int mo = 0; mo < 3; ++mo) for (uint32_t s = 1; s <= 40; ++s) {   // t12, 01:30:26: a stagger (4E4B), his Ki breaks in it, he stands up, attacks, is staggered again, changes his form, his Ki is back. The rhythm is back with that, not before
        static const int kMo[3] = {30005, 30100, 30150}; const N3RushCfg c = Tier(2 + mo); N3RushBeat b; N3BeatReset(&b, s); N3RushEvent e; memset(&e, 0, sizeof e); int back = 0; uint64_t row = 1; double fr = 0;
        for (uint64_t t = 1000; t < 26000; t += 12) {
            const int broken = t >= 11000 && t < 21000, m = t >= 10000 && t < 12900 ? kMo[mo] : t >= 12900 && t < 12960 ? 0 : t >= 15400 && t < 15500 ? 30005 : t >= 15500 && t < 21000 ? 6910 : 1060;
            fr += 12 * b.pct * .0006; if (fr > 120) { fr = 0; ++row; } N3BeatAct a; memset(&a, 0, sizeof a); a.ok = 1; a.row = m == 1060 ? row : 90000u + (uint64_t)m;
            a.down = broken; a.broke = N3MotionKind(m) == N3MO_BREAK; a.rising = N3MotionKind(m) == N3MO_OTHER; a.react = N3MotionKind(m) == N3MO_STAGGER || a.broke; if (m == 1060) { a.attack = 1; a.hit = 40; a.end = 55; a.rec = 118; a.past = fr >= 55 ? 1 : -1; }
            const int p = N3EvStep(&c, &b, &e, 0, &a, 0, 60, t); if (broken) CHECK(e.broke && p == 100 && !b.evKind && !b.keep && !e.began && e.linkOk && !e.floorAt && b.lead != 1 && b.cd == N3CD_FREE); if (t >= 21012) CHECK(!e.broke); if (e.began && t >= 11000 && !back) { back = 1; CHECK(t >= 20988 && t < 21024); }
        }
        CHECK(back); }
    for (int t = 2; t < 5; ++t) for (int base = 60; base <= 200; ++base) {   // the run's cards and later bosses count in every event, in % of its speed, and the events stay apart
        N3RushCfg c = Tier(t); const int own[4] = {N3EvPct(&c, 0), N3EvPct(&c, 1), N3EvPct(&c, 2), N3EvPct(&c, 3)}; c.basePct = base; int v[4]; for (int k = 0; k < 4; ++k) { v[k] = N3EvPct(&c, k); CHECK(base == 100 ? v[k] == own[k] : base < 100 ? v[k] < own[k] : v[k] > own[k] || base < 101); }
        CHECK(v[3] <= 178 && v[1] < v[0] && v[0] < v[2] && v[2] < v[3]); if (base >= 100) CHECK(v[2] - v[0] >= 28 && v[3] - v[2] >= 23); if (base == 107) CHECK(v[0] == 107 && v[1] == (own[1] * 107 + 50) / 100 && v[2] == (own[2] * 107 + 50) / 100 && v[3] == (t == 4 ? 178 : (own[3] * 107 + 50) / 100)); if (base == 95) CHECK(v[0] == 95 && v[3] == (own[3] * 95 + 50) / 100);
        CHECK(N3EvTopRate(&c) >= v[3] * 0.0006 - 1e-9); }   // the floor of a second counts with the faster speed too
    { N3RushCfg c = Tier(4); c.odPct = 200; CHECK(N3EvPct(&c, 3) == 190); c.basePct = 120; CHECK(N3EvPct(&c, 3) == 190); }   // Custom keeps its own
    for (int m = -1; m < 65536; ++m) { const int k = N3MotionKind(m); if ((m >= 6000 || m < 0) && m != 0xFFFFF) CHECK(!N3MotionMayRefuse(m, 1)); if (m >= 1000 && m < 6000) CHECK(N3MotionMayRefuse(m, 999)); if (m >= 0 && m < 1000) CHECK(N3MotionMayRefuse(m, 1) && !N3MotionMayRefuse(m, N3MO_ASKED)); if (m >= 30100 && m < 40000) CHECK(k == N3MO_BREAK); }
    printf("rush_event_test: %d checks, %d failed\n", checks, fails); return fails ? 1 : 0;
}
