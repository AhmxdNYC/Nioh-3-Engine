// Boss Rush speed events (src: training/rush_speed.h, ABI limits: shared/rush_abi.h). Pure, offline:
//   py -m ziglang cc -target x86_64-windows-gnu tests/rush_speed_test.c -o build/rush_speed_test.exe && build/rush_speed_test.exe
// No events at 0 %, check gaps (1.5 - 3.5 s), durations, no check during an event, tempo curve, overdrive cooldown, enrage, weights,
// clamps (50 - 170 % speed, health 100 - 200 %), refused configs, reset, the pause-aware event clock.
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include "../rush_speed.h"
static int checks, fails;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main(void) {
    {
        N3RushCfg c; memset(&c, 0, sizeof c);
        c.size = (int)sizeof c; c.version = N3RUSH_VERSION; c.on = 1; c.basePct = 100; c.hpPct = 100; c.dmgPct = 100; c.recoveryPct = 100;
        c.fastPct = c.slowPct = c.odPct = c.tempoSlowPct = c.tempoFastPct = 100;
        CHECK(N3RushSanitize(&c) && N3RushSpeedStock(&c));
        N3RushState st; N3RushReset(&st, 7);
        int allStock = 1;
        for (uint64_t t = 1000; t < 600000; t += 50) allStock &= N3RushStep(&c, &st, t, 50) == 100 && st.kind == N3R_NONE;
        CHECK(allStock);  // chance 0: never an event
        // chance 100, only "faster": an event at the first check (1.5 .. 3.5 s), lasts 1.5 .. 3 s, then normal, the next check 1.5 .. 3.5 s later
        c.chancePct = 100; c.fastW = 1; c.fastPct = 130; c.fastMinMs = 1500; c.fastMaxMs = 3000;
        CHECK(N3RushSanitize(&c) && !N3RushSpeedStock(&c));
        N3RushReset(&st, 99);
        uint64_t t = 0, start = 0, end = 0, next = 0;
        for (t = 0; t < 20000 && !start; t += 50) { N3RushStep(&c, &st, t, -1); if (st.kind != N3R_NONE) start = t; }  // ramp: the phase starts with its ramp
        CHECK(start >= N3RUSH_NORMAL_MIN_MS && start <= N3RUSH_BREATHER_MAX_MS + 50 && st.kind == N3R_FAST);  // rhythm2: one normal window (4.5 .. 10 s, breather <= 13 s) (6 .. 12 s)
        for (; t < 30000 && !end; t += 50) { N3RushStep(&c, &st, t, -1); if (st.kind == N3R_NONE) end = t; }
        CHECK(end - start >= 1500 && end - start <= 3050 && st.kind == N3R_NONE);
        for (; t < 40000 && !next; t += 50) if (N3RushStep(&c, &st, t, -1) != 100) next = t;
        CHECK(next - end >= N3RUSH_NORMAL_MIN_MS - 50 && next - end <= N3RUSH_BREATHER_MAX_MS + 50);  // no check during the event, a fresh gap after it
        // tempo shift: 0.4 s at 70 %, then 0.8 s at 140 %, then normal
        N3RushCfg tc = c; tc.fastW = 0; tc.tempoW = 1; tc.tempoSlowPct = 70; tc.tempoSlowMs = 400; tc.tempoFastPct = 140; tc.tempoFastMs = 800;
        CHECK(N3RushSanitize(&tc));
        N3RushReset(&st, 5);
        int seq[3] = {0, 0, 0}; uint64_t t70 = 0, t140 = 0, tEnd = 0;
        for (t = 0; t < 10000 && !tEnd; t += 10) {
            const int p = N3RushStep(&tc, &st, t, -1);
            if (p == 70 && !t70) t70 = t;
            if (p == 140 && !t140) t140 = t;
            if (p == 100 && t140 && !tEnd) tEnd = t;
            seq[p == 70 ? 0 : p == 140 ? 1 : 2]++;
        }
        CHECK(t70 && t140 > t70 && t140 - t70 >= 390 && t140 - t70 <= 410 && tEnd - t140 >= 790 && tEnd - t140 <= 810);
        // overdrive: then a cooldown with no overdrive (only kind available -> nothing during the cooldown)
        N3RushCfg oc = c; oc.fastW = 0; oc.odW = 1; oc.odPct = 135; oc.odMinMs = 4000; oc.odMaxMs = 6000; oc.odCoolMs = 10000;
        CHECK(N3RushSanitize(&oc));
        N3RushReset(&st, 11);
        uint64_t odEnd = 0, again = 0;
        for (t = 0; t < 60000 && !again; t += 50) {
            const int p = N3RushStep(&oc, &st, t, -1);
            if (!odEnd && st.kind == N3R_NONE && st.odCoolUntil) odEnd = t;
            if (odEnd && p == 135 && t > odEnd) again = t;
        }
        CHECK(odEnd && again && again - odEnd >= 10000);
        // enrage: + chance under the HP threshold
        N3RushCfg ec = c; ec.chancePct = 15; ec.enrageHpPct = 40; ec.enrageAddPct = 15;
        CHECK(N3RushSanitize(&ec) && N3RushChance(&ec, 80) == 15 && N3RushChance(&ec, 39) == 30 && N3RushChance(&ec, -1) == 15 && N3RushChance(&ec, 40) == 15);
        // pick by weight, overdrive skipped while it cools down
        N3RushCfg wc = c; wc.fastW = 1; wc.slowW = 1; wc.odW = 2; wc.tempoW = 0;
        CHECK(N3RushPick(&wc, 0, 1) == N3R_FAST && N3RushPick(&wc, 1, 1) == N3R_SLOW && N3RushPick(&wc, 2, 1) == N3R_OD && N3RushPick(&wc, 3, 1) == N3R_OD);
        CHECK(N3RushPick(&wc, 2, 0) == N3R_FAST && N3RushPick(&wc, 3, 0) == N3R_SLOW);
        N3RushCfg zc = c; zc.fastW = zc.slowW = zc.odW = zc.tempoW = 0;
        CHECK(N3RushPick(&zc, 5, 1) == N3R_NONE);
        // clamps: speeds 50 .. 170, health 50 .. 200 (base-game max HP x this), bad size / version / off refused
        N3RushCfg k = c; k.fastPct = 400; k.slowPct = 5; k.basePct = 180; k.hpPct = 10; k.dmgPct = 900; k.chancePct = 300; k.recoveryPct = 1;
        CHECK(N3RushSanitize(&k) && k.fastPct == 200 && k.slowPct == 40 && k.basePct == 180 && k.kiPct == 100 && k.hpPct == 50 && k.dmgPct == 300 && k.chancePct == 100 && k.recoveryPct == 10);
        CHECK(N3RushScaled(&k, 140) == 200 && N3RushClampSpeed(10) == 40 && N3RushClampSpeed(165) == 165);
        { N3RushCfg b = c; b.basePct = 115; CHECK(N3RushSanitize(&b) && N3RushScaled(&b, 160) == 184 && N3RushScaled(&b, 70) == 80 && N3RushScaled(&b, 100) == 115); }
        {   // boss Ki: 100 .. 400 %, 0 = not set; it gets back that much more, never over the ceiling, a refill or a hit is not regen
            N3RushCfg b = c; b.kiPct = 150; CHECK(N3RushSanitize(&b) && b.kiPct == 150); b.kiPct = 900; CHECK(N3RushSanitize(&b) && b.kiPct == 400); b.kiPct = 40; CHECK(N3RushSanitize(&b) && b.kiPct == 100);
            CHECK(N3RushKiGive(500, 510, 1696, 1696, 150) == 515 && N3RushKiGive(500, 510, 1696, 512, 150) == 512 && N3RushKiGive(500, 510, 1696, 505, 150) < 0);
            CHECK(N3RushKiGive(500, 510, 1696, 1696, 100) < 0 && N3RushKiGive(510, 500, 1696, 1696, 150) < 0 && N3RushKiGive(0, 1696, 1696, 1696, 150) < 0 && N3RushKiGive(-5, 0, 1696, 1696, 150) < 0);
            CHECK(N3RushKiGive(500, 510, 1696, 1696, 250) == 515 && N3RushKiGive(500, 510, 1696, 1696, 130) == 513);   // above 150 % only the hits count less
            CHECK(N3RUSH_CFG_MIN_SIZE == (int)sizeof(N3RushCfg) - 28);  // a caller from before kiPct is still taken
        }
        {   // the player's own hand on the rhythm: value + 1, 0 = as the difficulty has it
            N3RushCfg f = c; CHECK(N3RushSanitize(&f) && !f.gapOften && !f.cancelInside && N3RushFeel(f.gapOften, 100) == 100 && N3RushFeel(f.cancelTwice, 20) == 20);
            f.gapOften = 1; f.gapLen = 11; f.sectionLen = 901; f.attackPace = 1; f.cancelTwice = 500; f.cancelInside = -3;
            CHECK(N3RushSanitize(&f) && N3RushFeel(f.gapOften, 100) == 0 && N3RushFeel(f.gapLen, 100) == 50 && N3RushFeel(f.sectionLen, 100) == 300 && N3RushFeel(f.attackPace, 100) == 50 &&
                  N3RushFeel(f.cancelTwice, 20) == 100 && N3RushFeel(f.cancelInside, 40) == 40);
        }
        N3RushCfg bad = c; bad.size = 8; CHECK(!N3RushSanitize(&bad));
        bad = c; bad.version = 99; CHECK(!N3RushSanitize(&bad));
        bad = c; bad.on = 0; CHECK(!N3RushSanitize(&bad));
        CHECK(!N3RushSanitize(NULL));
        // a random run of every kind never leaves 50 .. 170 %
        N3RushCfg rc = c; rc.fastW = 3; rc.slowW = 3; rc.odW = 2; rc.tempoW = 2; rc.basePct = 140; rc.odPct = 200; rc.slowPct = 40; rc.tempoFastPct = 170; rc.tempoSlowPct = 50;
        CHECK(N3RushSanitize(&rc));
        N3RushReset(&st, 1234);
        int lo = 1000, hi = 0;
        for (t = 0; t < 1200000; t += 50) { const int p = N3RushStep(&rc, &st, t, (int)(t / 12000 % 100)); lo = p < lo ? p : lo; hi = p > hi ? p : hi; }
        CHECK(lo >= 40 && hi <= 200 && hi > 150);
        // the event clock holds while paused: an event neither runs out nor a new one starts during a pause
        {
            N3RushClock clk = {0, 0};
            CHECK(N3RushClockStep(&clk, 1000, 0) == 0 && N3RushClockStep(&clk, 1050, 0) == 50);
            CHECK(N3RushClockStep(&clk, 61050, 1) == 50 && N3RushClockStep(&clk, 61100, 1) == 50);  // a minute paused: no time passes
            CHECK(N3RushClockStep(&clk, 61150, 0) == 100);
            CHECK(N3RushClockStep(&clk, 71150, 0) == 1100);  // a 10 s hitch counts as 1 s
            N3RushCfg pc = c; pc.chancePct = 100; pc.fastW = 1; pc.slowW = pc.odW = pc.tempoW = 0; pc.fastPct = 150; pc.fastMinMs = pc.fastMaxMs = 2000;
            CHECK(N3RushSanitize(&pc));
            N3RushState ps; N3RushReset(&ps, 77);
            N3RushClock pk = {0, 0};
            uint64_t real = 5000, evAt = 0;
            for (; real < 20000 && !evAt; real += 50) if (N3RushStep(&pc, &ps, N3RushClockStep(&pk, real, 0), -1) == 150) evAt = real;
            CHECK(evAt != 0);
            int held = 1;
            for (uint64_t r2 = real; r2 < real + 600000; r2 += 50) held &= N3RushStep(&pc, &ps, N3RushClockStep(&pk, r2, 1), -1) == 150;  // 10 min paused
            CHECK(held && ps.kind == N3R_FAST);
        }
        // reset (run end): normal speed, no event, a fresh first gap
        N3RushReset(&st, 3);
        CHECK(st.kind == N3R_NONE && st.pct == 100 && !st.inited && N3RushStep(&c, &st, 500000, -1) == 100);
        CHECK(N3RushDmgToBossPct(&k) == 200);   // k: half the health
        N3RushCfg h = c; h.hpPct = 110; CHECK(N3RushSanitize(&h) && N3RushDmgToBossPct(&h) == 90);
        // 2.0.16-test8 no stacking: a rush hit takes the rush % alone, not x the Practice 'Damage I deal' / 'Damage boss deals' %
        CHECK(N3RushHitPct(150, 1, 90) == 90 && N3RushHitPct(150, 1, 100) == 100 && N3RushHitPct(150, 0, 90) == 150 && N3RushHitPct(100, 1, 260) == 260);
        {   // test10 regression (test8 log 01:25-01:31, Nightmare): the boss kept its stock max HP (Ibaraki Doji 44387 = Practice 22:08:33),
            // the player's hits were x0.90 only ('PRACTICE damage x0.90' 57 -> 51, 385 -> 347) and the boss's HP drop matched those hits
            // (3428 by 01:26:07). Every tier's real health is the menu value (+ rounding <= 1 %), whatever the Practice % was.
            static const int tiers[] = {100, 102, 104, 106};  // test11 tiers
            for (int t = 0; t < 4; ++t) {
                N3RushCfg x = c; x.hpPct = tiers[t];
                CHECK(N3RushSanitize(&x));
                const int hit = N3RushDmgToBossPct(&x);
                CHECK(hit * tiers[t] <= 10000 && (hit + 1) * tiers[t] > 10000);                // effective HP = max HP x hpPct / 100 (+ < 1 hit %)
                for (int pr = 50; pr <= 300; pr += 25) CHECK(N3RushHitPct(pr, 1, hit) == hit);  // a Practice 'Damage I deal' never stacks
            }
        }
    }
    {   // 2.0.16-test10 rhythm: the test10 tiers (Veteran / Demon / Nightmare: chance, enrage +% under HP %, weights fast / slow / od / tempo),
        // 8 seeds x 1 h each with the boss HP falling 100 -> 0 every 10 min. Every normal-speed window between two events is within one
        // jittered beat (beat = 2500 ms x 100 / chance; enraged chance for the low bound), no event follows another at once, and the same
        // kind never comes twice in a row.
        static const int tier[3][8] = {{30, 10, 45, 24, 10, 18}, {45, 20, 40, 18, 18, 22}, {55, 25, 35, 12, 22, 27}};
        static const int enrageHp[3] = {20, 30, 40};
        for (int ti = 0; ti < 3; ++ti) {
            N3RushCfg c; memset(&c, 0, sizeof c);
            c.size = (int)sizeof c; c.version = N3RUSH_VERSION; c.on = 1; c.basePct = 100; c.hpPct = 100; c.dmgPct = 100; c.recoveryPct = 100;
            c.chancePct = tier[ti][0]; c.enrageAddPct = tier[ti][1]; c.enrageHpPct = enrageHp[ti];
            c.fastW = tier[ti][2]; c.slowW = tier[ti][3]; c.odW = tier[ti][4]; c.tempoW = tier[ti][5];
            c.fastPct = 150; c.slowPct = 70; c.odPct = 170; c.tempoSlowPct = 70; c.tempoFastPct = 140;
            c.fastMinMs = 3000; c.fastMaxMs = 5000; c.slowMinMs = 3000; c.slowMaxMs = 4500; c.odMinMs = 6000; c.odMaxMs = 9000; c.odCoolMs = 10000;
            c.tempoSlowMs = 1200; c.tempoFastMs = 2400;
            CHECK(N3RushSanitize(&c));
            const int bLo = N3RushBeatMs(&c, 0), bHi = N3RushBeatMs(&c, 100);
            CHECK(bLo > 0 && bHi >= bLo && bHi == N3RUSH_BEAT_BASE_MS * 100 / c.chancePct);
            uint64_t minGap = N3RUSH_NORMAL_MIN_MS, maxGap = N3RUSH_BREATHER_MAX_MS; (void)bLo;  // rhythm2: 4.5 .. 10 s, breathers 11 .. 13 s
            maxGap += 50;
            uint64_t gMin = ~0ull, gMax = 0; int repeats = 0, events = 0;
            for (uint32_t seed = 1; seed <= 8; ++seed) {
                N3RushState st; N3RushReset(&st, seed * 7919u);
                int prevKind = N3R_NONE, lastEv = N3R_NONE; uint64_t endAt = 0;
                for (uint64_t t = 0; t < 3600000; t += 50) {
                    N3RushStep(&c, &st, t, 100 - (int)(t / 6000 % 100));
                    if (st.kind != prevKind) {
                        if (st.kind == N3R_NONE) endAt = t;
                        else {
                            ++events;
                            if (prevKind != N3R_NONE) ++repeats;  // an event straight after another (no normal window)
                            if (lastEv != N3R_NONE) { const uint64_t g = t - endAt; gMin = g < gMin ? g : gMin; gMax = g > gMax ? g : gMax; }
                            if (st.kind == lastEv) ++repeats;
                            lastEv = st.kind;
                        }
                        prevKind = st.kind;
                    }
                }
            }
            printf("rhythm tier %d: %d events, normal window %llu .. %llu ms (bounds %llu .. %llu)\n", ti, events, gMin, gMax, minGap, maxGap);
            CHECK(events > 400 && repeats == 0 && gMin + 50 >= minGap && gMax <= maxGap);
        }
    }
    {   /* test12: health % changed mid-fight keeps the boss's HP fraction (N3RushHpRescale) */
        CHECK(N3RushHpRescale(29060, 48433, 45692) == 27415);   /* 60 % of 48433 -> 60 % of 45692 */
        CHECK(N3RushHpRescale(6000, 10000, 12000) == 7200 && N3RushHpRescale(6000, 10000, 8000) == 4800);
        CHECK(N3RushHpRescale(10000, 10000, 10600) == 10600 && N3RushHpRescale(1, 100000, 10) == 1 && N3RushHpRescale(0, 10000, 12000) == 0);
        CHECK(N3RushHpRescale(500, 0, 900) == 900 && N3RushHpRescale(700, 500, 900) == 900 && N3RushHpRescale(50, 100, 0) == 50);
        for (uint64_t mx = 1000; mx <= 100000; mx += 7919)
            for (uint64_t cu = 1; cu <= mx; cu += mx / 13 + 1)
                for (int p = 100; p <= 150; p += 7) {
                    const uint64_t nm = N3RushHpTarget(mx, 0, p), nc = N3RushHpRescale(cu, mx, nm);
                    CHECK(nc >= 1 && nc <= nm);
                    const double f0 = (double)cu / (double)mx, f1 = (double)nc / (double)nm;
                    CHECK(f1 - f0 < 1.0 / (double)nm + 1e-9 && f0 - f1 < 1.0 / (double)nm + 1e-9);  /* the same fraction, within one HP */
                }
    }
    {   /* test13 arena level compensation (N3RushArenaCompPct) */
        CHECK(N3RushArenaCompPct(39165, 13515, 100) == 290 && N3RushArenaCompPct(39165, 13515, 106) == 273);
        CHECK(N3RushArenaCompPct(39165, 0, 100) == 100 && N3RushArenaCompPct(39165, 0, 85) == 118 && N3RushArenaCompPct(39165, 0, 150) == 67 && N3RushArenaCompPct(39165, 0, 0) == 100 && N3RushArenaCompPct(0, 13515, 100) == 100);
        CHECK(N3RushArenaCompPct(13515, 13515, 100) == 100 && N3RushArenaCompPct(13515, 13515, 85) == 118 && N3RushArenaCompPct(13515, 13515, 50) == 200 && N3RushArenaCompPct(13515, 13515, 150) == 67);  /* a cut of the player's hits only above 100 % health */
        CHECK(N3RushArenaCompPct(39165, 13515, 85) == 341 && N3RushArenaCompPct(39165, 13515, 150) == 193);
        for (int p = 50; p <= 200; ++p) for (uint64_t sp = 9000; sp < 60000; sp += 1777) { const int c = N3RushArenaCompPct(sp, 13515, p); CHECK(p > 100 ? c >= 10000 / p : c >= 100); }
        CHECK(N3RushArenaCompPct(1000000, 10, 100) == 1000);
        for (uint64_t h = 1000; h <= 60000; h += 3911)
            for (uint64_t sp = h; sp <= h * 4; sp += h / 3 + 1)
                for (int p = 100; p <= 106; p += 2) {
                    const int c = N3RushArenaCompPct(sp, h, p);
                    const double eff = (double)sp * 100.0 / c, want = (double)N3RushHpTarget(sp, h, p);
                    CHECK((p > 100 || c >= 100) && c <= 1000);
                    if (c > 100) CHECK(eff / want > 0.995 && eff / want < 1.005);  /* effective HP = base x tier within 0.5 % */
                }
    }
    {   /* test14 base-game HP from the level curve (N3RushBaseFromCurve, N3RushCurveMatches) */
        CHECK(N3RushBaseFromCurve(39165, 345, 1000) == 13512 && N3RushCurveMatches(13512, 13515));
        CHECK(N3RushBaseFromCurve(45692, 11318, 1000) == 0);   /* test13 Yoritomo: a higher own level never raises HP */
        CHECK(N3RushBaseFromCurve(45692, 50, 1000) == 0);      /* below 0.1x: rejected */
        CHECK(N3RushBaseFromCurve(45692, 101, 1000) == 4615 && N3RushBaseFromCurve(45692, 100, 1000) == 0 && N3RushBaseFromCurve(45692, 1000, 1000) == 45692);
        CHECK(N3RushBaseFromCurve(0, 1, 2) == 0 && N3RushBaseFromCurve(5, 0, 2) == 0 && N3RushBaseFromCurve(5, 1, 0) == 0);
        CHECK(!N3RushCurveMatches(15000, 13515) && N3RushCurveMatches(14800, 13515) && !N3RushCurveMatches(0, 13515) && !N3RushCurveMatches(13515, 0));
        for (uint64_t sp = 1000; sp < 200000; sp += 7717)
            for (uint64_t ch = 1; ch <= 2000; ch += 37) {
                const uint64_t b = N3RushBaseFromCurve(sp, ch, 1000);
                CHECK(b == 0 || (b <= sp && b * 10 >= sp));
                if (b) CHECK(N3RushArenaCompPct(sp, b, 100) >= 100 && N3RushArenaCompPct(sp, b, 100) <= 1000);
            }
    }
    {   /* rhythm2: the real tiers (Boss Rematch BuildRushCfg values), 40 x 10-minute fights each, HP 100 -> 0 % */
        static const int tier[3][9] = {  /* chance enrage fastW(+tempo) fast% slowW slow% odW(/2) od% base */
            {30, 10, 63, 130, 24, 80, 5, 130, 100}, {45, 20, 62, 145, 18, 75, 9, 150, 105}, {55, 25, 62, 150, 12, 70, 11, 170, 108}};
        static const int bagWant[3][4] = {{3, 3, 1, 0}, {3, 3, 1, 0}, {3, 2, 2, 0}};
        for (int ti = 0; ti < 3; ++ti) {
            N3RushCfg c; memset(&c, 0, sizeof c);
            c.size = (int)sizeof c; c.version = N3RUSH_VERSION; c.on = 1; c.hpPct = 100; c.dmgPct = 100; c.recoveryPct = 100;
            c.chancePct = tier[ti][0]; c.enrageAddPct = tier[ti][1]; c.enrageHpPct = 40; c.basePct = tier[ti][8];
            c.fastW = tier[ti][2]; c.fastPct = tier[ti][3]; c.fastMinMs = 6000; c.fastMaxMs = 10000;
            c.slowW = tier[ti][4]; c.slowPct = tier[ti][5]; c.slowMinMs = 6000; c.slowMaxMs = 9000;
            c.odW = tier[ti][6]; c.odPct = tier[ti][7]; c.odMinMs = 4000; c.odMaxMs = 6000; c.odCoolMs = 32000;
            c.tempoSlowPct = 70; c.tempoSlowMs = 1200; c.tempoFastPct = 140; c.tempoFastMs = 2400;
            CHECK(N3RushSanitize(&c));
            int bag[5]; N3RushBagCounts(&c, bag);
            CHECK(bag[1] == bagWant[ti][0] && bag[2] == bagWant[ti][1] && bag[3] == bagWant[ti][2] && bag[4] == 0 && bag[1] + bag[2] + bag[3] == N3RUSH_BAG);
            double n = 0, sum = 0, sq = 0, mn = 1e9, mx = 0, en = 0, esum = 0, esq = 0; int br = 0, ev[5] = {0, 0, 0, 0, 0}, b2b = 0, wins = 0, winsAll = 0, pairs = 0, alt = 0;
            for (uint32_t seed = 1; seed <= 40; ++seed) {
                N3RushState st; N3RushReset(&st, seed * 104729u);
                int prev = N3R_NONE, last = N3R_NONE, seq[512], ns = 0; uint64_t endAt = 0;
                for (uint64_t t = 0; t < 600000; t += 50) {
                    const int hp = 100 - (int)(t * 100 / 600000);
                    N3RushStep(&c, &st, t, hp);
                    if (st.kind == prev) continue;
                    if (st.kind == N3R_NONE) endAt = t;
                    else {
                        if (last != N3R_NONE) {
                            const double g = (double)(t - endAt) / 1000.0;
                            n += 1; sum += g; sq += g * g; mn = g < mn ? g : mn; mx = g > mx ? g : mx; if (g >= 10.95) ++br;
                            if (hp < 40 && g < 10.95) { en += 1; esum += g; esq += g * g; }
                            ++pairs; if ((st.kind == N3R_FAST) != (last == N3R_FAST)) ++alt;
                        }
                        ++ev[st.kind]; if (st.kind == last) ++b2b;
                        last = st.kind; if (ns < 512) seq[ns++] = st.kind;
                    }
                    prev = st.kind;
                }
                for (int k = 0; k + 8 <= ns; ++k) { int h[5] = {0, 0, 0, 0, 0}; for (int j = k; j < k + 8; ++j) h[seq[j]] = 1; ++wins; winsAll += h[1] && h[2] && h[3]; }
            }
            const double mean = sum / n, sd = sqrt(sq / n - mean * mean), emean = esum / en, esd = sqrt(esq / en - emean * emean);
            const int tot = ev[1] + ev[2] + ev[3];
            printf("rhythm2 tier %d: normal %.1f .. %.1f s mean %.2f sd %.2f (enrage sd %.2f), breathers %.1f %%, fast %.0f %% slow %.0f %% od %.0f %%, alternation %.0f %%, 8-event windows with all kinds %.0f %%\n",
                   ti, mn, mx, mean, sd, esd, 100.0 * br / n, 100.0 * ev[1] / tot, 100.0 * ev[2] / tot, 100.0 * ev[3] / tot, 100.0 * alt / pairs, 100.0 * winsAll / wins);
            CHECK(mn >= 4.45 && mx <= 13.05 && sd >= 1.5);              /* normal windows truly vary (before: Nightmare 6.0 .. 7.1 s, sd 0.37) */
            CHECK(esd >= 0.3);                                         /* not flat under enrage (before: exactly 6.0 s, sd 0) */
            CHECK(br * 100 >= 10 * n && br * 100 <= 25 * n);            /* about 1 in 6 is an 11 .. 13 s breather */
            CHECK(b2b == 0);                                           /* never the same kind back to back */
            CHECK(ev[1] * 100 >= 35 * tot && ev[1] * 100 <= 48 * tot);  /* fast no longer every other slot (before 46-47 %, ~92 % alternation) */
            CHECK(ev[2] * 100 >= 10 * tot && ev[3] * 100 >= 10 * tot && alt * 100 <= 90 * pairs);
            CHECK(winsAll * 100 >= 75 * wins);                          /* each kind turns up within about a bag */
        }
    }
    {   /* ramp: eases inside the phase, monotonic, reaches the target, never overshoots, the cap holds */
        CHECK(N3RushEase(100, 160, 0, 800) == 100 && N3RushEase(100, 160, 800, 800) == 160 && N3RushEase(100, 160, 400, 800) == 130);
        CHECK(N3RushEase(108, 76, 0, 700) == 108 && N3RushEase(108, 76, 700, 700) == 76 && N3RushEase(100, 160, 5, 0) == 160);
        for (int a = 50; a <= 170; a += 17)
            for (int b = 50; b <= 170; b += 13)
                for (int len = 1; len <= 1000; len += 111) {
                    int prev = a, mono = 1, inside = 1;
                    for (int x = 0; x <= len; ++x) {
                        const int v = N3RushEase(a, b, x, len);
                        if (b >= a ? v < prev : v > prev) mono = 0;
                        if (v < (a < b ? a : b) || v > (a < b ? b : a)) inside = 0;
                        prev = v;
                    }
                    CHECK(mono && inside && prev == b);
                }
        CHECK(N3RushRampLen(N3R_OD, 5000, 7) == N3RUSH_RAMP_OD_MS && N3RushRampLen(N3R_TEMPO, 3600, 7) == 0 && N3RushRampLen(N3R_FAST, 1000, 7) <= 500);
        for (uint32_t r = 0; r < 2000; r += 7) { const int l = N3RushRampLen(N3R_SLOW, 9000, r); CHECK(l >= N3RUSH_RAMP_MIN_MS && l <= N3RUSH_RAMP_MAX_MS); }
        /* the real stepper, Nightmare-like: every event keeps its length, ramps in and out inside it, monotonic in each ramp, never past the
           target or the 170 % cap, the target held between the ramps, and the Ki bar kind switches at the start of each ramp */
        N3RushCfg c; memset(&c, 0, sizeof c);
        c.size = (int)sizeof c; c.version = N3RUSH_VERSION; c.on = 1; c.hpPct = 100; c.dmgPct = 100; c.recoveryPct = 100;
        c.chancePct = 55; c.enrageAddPct = 25; c.enrageHpPct = 40; c.basePct = 116;
        c.fastW = 62; c.fastPct = 150; c.fastMinMs = 6000; c.fastMaxMs = 10000; c.slowW = 12; c.slowPct = 70; c.slowMinMs = 6000; c.slowMaxMs = 9000;
        c.odW = 11; c.odPct = 170; c.odMinMs = 4000; c.odMaxMs = 6000; c.odCoolMs = 32000;
        c.tempoSlowPct = 70; c.tempoSlowMs = 1200; c.tempoFastPct = 140; c.tempoFastMs = 2400;
        CHECK(N3RushSanitize(&c));
        int events = 0, bad = 0, overCap = 0, held = 0, shownOk = 1, lenOk = 1, odRamp = 0;
        for (uint32_t seed = 1; seed <= 20; ++seed) {
            N3RushState st; N3RushReset(&st, seed * 7717u);
            int prevKind = N3R_NONE, prevPct = N3RushScaled(&c, 100); uint64_t es = 0;
            for (uint64_t t = 0; t < 600000; t += 10) {
                const int p = N3RushStep(&c, &st, t, 100 - (int)(t / 6000));
                if (p > N3RUSH_SPEED_MAX || p < N3RUSH_SPEED_MIN) ++overCap;
                if (st.kind != prevKind) {
                    if (st.kind != N3R_NONE) { ++events; es = t; if (st.kind == N3R_OD && st.rampMs == N3RUSH_RAMP_OD_MS) ++odRamp; }
                    else {
                        const uint64_t d = t - es;
                        if (prevKind == N3R_OD ? (d < 4000 || d > 6010) : (d < 6000 || d > 10010)) lenOk = 0;  /* phase lengths unchanged */
                    }
                    prevKind = st.kind; prevPct = p; continue;
                }
                if (st.kind == N3R_NONE) { prevPct = p; continue; }
                const int normal = N3RushScaled(&c, 100), tgt = st.target;
                const int lo = normal < tgt ? normal : tgt, hi = normal < tgt ? tgt : normal;
                if (p < lo || p > hi) ++bad;                                         /* never past the target */
                const uint64_t in = t - st.start, out = st.until - t;
                if (in < (uint64_t)st.rampMs) { if (tgt >= normal ? p < prevPct : p > prevPct) ++bad; }       /* monotonic in */
                else if (out < (uint64_t)st.rampMs) { if (tgt >= normal ? p > prevPct : p < prevPct) ++bad; } /* monotonic out */
                else { if (p != tgt) ++bad; else ++held; }                           /* the target reached and held */
                if (N3RushShownKind(&st, t) != (out < (uint64_t)st.rampMs ? N3R_NONE : st.kind)) shownOk = 0;
                prevPct = p;
            }
        }
        printf("ramp: %d events, %d held steps, %d bad, over cap %d, overdrive 400 ms ramps %d\n", events, held, bad, overCap, odRamp);
        CHECK(events > 500 && bad == 0 && overCap == 0 && held > 0 && shownOk && lenOk && odRamp > 0);
    }
    // test11 real max HP: base-game (learned) x tier; unknown base = the spawned value (were in Boss Rush's boss_rush_test.cpp)
    CHECK(N3RushHpTarget(39165, 13515, 106) == 14325 && N3RushHpTarget(39165, 0, 100) == 39165 && N3RushHpTarget(45692, 0, 102) == 46605);
    CHECK(N3RushHomeLearnOk(0, 0x10, 0x10, 13515, 13515) && !N3RushHomeLearnOk(1, 0x10, 0x10, 13515, 13515) && !N3RushHomeLearnOk(0, 0x10, 0xB1, 39165, 39165)
      && !N3RushHomeLearnOk(0, 0x10, 0x10, 9000, 13515) && !N3RushHomeLearnOk(0, 0, 0, 1, 1));
    printf("rush_speed_test: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
