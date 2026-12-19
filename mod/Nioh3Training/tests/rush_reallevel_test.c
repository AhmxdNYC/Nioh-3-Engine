// Boss Rush real boss level, pure decisions (src: training/rush_reallevel_calc.h). Offline:
//   py -m ziglang cc -target x86_64-windows-gnu tests/rush_reallevel_test.c -o build/rush_reallevel_test.exe && build/rush_reallevel_test.exe
// Values from the logs: Yamagata (chr 307259) 39165 HP at level 77 in REA75, 13515 at home (level 1), curve 901 / 2611 (03:32:53.752);
// Yoritomo (chr 16102) 45692 at level 77, 51712 after test13's re-level to 91 (HB 03:21:58.888; the log's 517120 was a format bug).
// Ibaraki Doji (chr 894462) in his OWN arena REA75 (11:20:56): level 77 / 44387 HP at home, record j1 85 -> 47753 (the record is not his home level).
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../../training/rush_reallevel_calc.h"
static int checks, fails;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main(void) {
    uint64_t p = 0;
    {   /* the prediction: Yamagata exact, Yoritomo's real level-91 HP gives curve(91) ~ 2955 */
        CHECK(N3RlPredict(39165, 901, 2611) == 13515);
        CHECK(N3RlPredict(45692, 2955, 2611) == 51712);
        CHECK(N3RlPredict(0, 1, 2) == 0 && N3RlPredict(5, 0, 2) == 0 && N3RlPredict(5, 1, 0) == 0);
    }
    {   /* the plan */
        /* N3RlPlan(arenaL, ownL, curveArena, curveOwn, arenaMax, atHome, learnedHome, &pred) */
        CHECK(N3RlPlan(77, 1, 2611, 901, 39165, 0, 13515, &p) == N3RL_GO && p == 13515);       /* Yamagata in REA75: lowered, home confirms */
        CHECK(N3RlPlan(77, 1, 2611, 901, 39165, 0, 0, &p) == N3RL_GO && p == 13515);           /* a lowering needs no learned HP */
        CHECK(N3RlPlan(77, 1, 2611, 901, 39165, 0, 20000, &p) == N3RL_HOME_MISMATCH);          /* the learned home HP disagrees: not written */
        /* Ibaraki Doji (chr 894462) in his OWN arena REA75 (11:20:56): level 77 = his home, 44387 = his stock HP; record j1 85 -> 47753 */
        CHECK(N3RlPlan(77, 85, 2611, 2809, 44387, 1, 0, &p) == N3RL_AT_HOME && p == 0);
        CHECK(N3RlPlan(77, 85, 2611, 2809, 44387, 1, 44387, &p) == N3RL_AT_HOME);
        CHECK(N3RlPlan(77, 85, 2611, 2809, 44387, 0, 0, &p) == N3RL_RAISE_UNPROVEN && p == 47753); /* elsewhere: a raise nobody confirmed */
        CHECK(N3RlPlan(77, 85, 2611, 2809, 44387, 0, 44387, &p) == N3RL_HOME_MISMATCH && p == 47753); /* learned 44387 refutes record 85 */
        /* Yoritomo (chr 16102) in REA75: record 91 -> 51712, unproven until a learned home HP confirms it */
        CHECK(N3RlPlan(77, 91, 2611, 2955, 45692, 0, 0, &p) == N3RL_RAISE_UNPROVEN && p == 51712);
        CHECK(N3RlPlan(77, 91, 2611, 2955, 45692, 0, 51712, &p) == N3RL_GO && p == 51712);
        CHECK(N3RlPlan(77, 91, 2611, 2955, 45692, 0, 50000, &p) == N3RL_GO);                    /* within 10 %, nearer the prediction */
        CHECK(N3RlPlan(77, 91, 2611, 2955, 45692, 0, 47000, &p) == N3RL_HOME_MISMATCH);         /* within 10 % but nearer the arena's HP */
        CHECK(N3RlHomeConfirms(13515, 39165, 13515) && !N3RlHomeConfirms(47753, 44387, 44387) && !N3RlHomeConfirms(51712, 45692, 0));
        CHECK(N3RlPlan(77, 91, 2611, 2955, 45692, 0, 45692, &p) == N3RL_HOME_MISMATCH);         /* home = the arena's HP: record wrong */
        CHECK(N3RlPlan(10, 900, 1000, 10001, 5000, 0, 50005, &p) == N3RL_RANGE && p == 50005);  /* over 10x: implausible even confirmed */
        CHECK(N3RlPlan(10, 900, 1000, 10000, 5000, 0, 50000, &p) == N3RL_GO && p == 50000);     /* exactly 10x: allowed */
        CHECK(N3RlPlan(77, 77, 2611, 2611, 45692, 0, 0, &p) == N3RL_SAME && p == 0);
        CHECK(N3RlPlan(77, 0, 2611, 901, 39165, 0, 0, &p) == N3RL_OWN_BAD && N3RlPlan(77, 1000, 2611, 901, 39165, 0, 0, &p) == N3RL_OWN_BAD);
        CHECK(N3RlPlan(77, 1, 0, 901, 39165, 0, 0, &p) == N3RL_NO_CURVE && N3RlPlan(77, 1, 2611, 0, 39165, 0, 0, &p) == N3RL_NO_CURVE);
        CHECK(N3RlPlan(77, 1, 2611, 901, 0, 0, 0, &p) == N3RL_NO_CURVE);
        CHECK(N3RlPlan(300, 1, 10000, 901, 100000, 0, 0, &p) == N3RL_RANGE && p == 9010);        /* under 0.1x: implausible */
        CHECK(N3RlPlan(300, 1, 9010, 901, 100000, 0, 0, &p) == N3RL_GO && p == 10000);           /* exactly 0.1x: allowed */
        CHECK(N3RlPlan(80, 79, 2611, 2611, 45692, 0, 0, &p) == N3RL_GO && p == 45692);           /* a flat curve step: same HP, not a raise */
        CHECK(!N3RlPlanRaises(13515, 39165) && N3RlPlanRaises(51712, 45692) && !N3RlPlanRaises(45692, 45692));
        /* at home: same world, within 40 m of the row's boss position (cm) */
        CHECK(N3RlAtHome(0xB1, 0xB1, 300, 0, 800) && !N3RlAtHome(0xB1, 0xB1, 4001, 0, 0) && N3RlAtHome(0xB1, 0xB1, 0, 0, 4000));
        CHECK(!N3RlAtHome(0xB1, 0x4B, 0, 0, 0) && !N3RlAtHome(-1, 0xB1, 0, 0, 0) && !N3RlAtHome(0, 0, 0, 0, 0));
    }
    {   /* the check after the recompute */
        CHECK(N3RlCheck(1, 1, 13515, 39165, 13515, 13515, 0) == N3RL_GO);
        CHECK(N3RlCheck(1, 1, 13515, 39165, 14800, 14800, 0) == N3RL_GO);                     /* within 10 % */
        CHECK(N3RlCheck(1, 1, 13515, 39165, 15000, 15000, 0) == N3RL_OFF_CURVE);
        CHECK(N3RlCheck(1, 1, 13515, 39165, 12164, 12164, 0) == N3RL_GO && N3RlCheck(1, 1, 13515, 39165, 12163, 12163, 0) == N3RL_OFF_CURVE);
        CHECK(N3RlCheck(1, 77, 13515, 39165, 13515, 13515, 0) == N3RL_READBACK);
        CHECK(N3RlCheck(1, 1, 13515, 39165, 13515, 10000, 0) == N3RL_NOT_FULL && N3RlCheck(1, 1, 13515, 39165, 0, 0, 0) == N3RL_NOT_FULL);
        CHECK(N3RlCheck(1, 1, 13515, 39165, 39166, 39166, 0) == N3RL_ABOVE_ARENA);
        CHECK(N3RlCheck(91, 91, 51712, 45692, 51712, 51712, 0) == N3RL_ABOVE_ARENA);          /* test13's real result: above the arena */
        CHECK(N3RlCheck(91, 91, 51712, 45692, 51712, 51712, 1) == N3RL_GO);                    /* test13's real result, kept with raising */
        CHECK(N3RlCheck(91, 91, 51712, 45692, 56883, 56883, 1) == N3RL_GO && N3RlCheck(91, 91, 51712, 45692, 56884, 56884, 1) == N3RL_OFF_CURVE);
        CHECK(N3RlCheck(91, 77, 51712, 45692, 45692, 45692, 1) == N3RL_READBACK);
        CHECK(N3RlCheck(91, 91, 51712, 45692, 517120, 517120, 1) == N3RL_OFF_CURVE);          /* a real 10x would be caught */
        CHECK(N3RlCheck(1, 1, 0, 39165, 13515, 13515, 0) == N3RL_OFF_CURVE);
    }
    {   /* every plan that says GO without a learned HP never predicts above the arena or under 0.1x, and a result equal to the prediction passes */
        int bad = 0;
        for (uint64_t ca = 1; ca <= 4000; ca += 37)
            for (uint64_t co = 1; co <= 4000; co += 41)
                for (uint64_t m = 1000; m <= 600000; m = m * 3 + 7) {
                    uint64_t q = 0;
                    if (N3RlPlan(50, 10, ca, co, m, 0, 0, &q) != N3RL_GO) continue;  /* no learned HP: lowerings only */
                    if (q > m || q * 10 < m || N3RlCheck(10, 10, q, m, q, q, 0) != N3RL_GO) ++bad;
                }
        CHECK(bad == 0);
    }
    {   /* with a confirming learned home HP: a GO plan stays within 0.1x .. 10x, and a result equal to the prediction passes; one 10 % off fails */
        int bad = 0, gos = 0;
        for (uint64_t ca = 1; ca <= 4000; ca += 37)
            for (uint64_t co = 1; co <= 40000; co += 211)
                for (uint64_t m = 1000; m <= 600000; m = m * 3 + 7) {
                    uint64_t q = 0;
                    if (N3RlPlan(50, 10, ca, co, m, 0, N3RlPredict(m, co, ca), &q) != N3RL_GO) continue;  /* a learned HP that confirms */
                    ++gos;
                    if (q * 10 < m || q > m * 10 || N3RlCheck(10, 10, q, m, q, q, N3RlPlanRaises(q, m)) != N3RL_GO) ++bad;
                    if (q >= 100 && N3RlCheck(10, 10, q, m, q + q / 10 + 1, q + q / 10 + 1, 1) != N3RL_OFF_CURVE) ++bad;
                }
        CHECK(bad == 0 && gos > 1000);
    }
    {   /* hold watch, home match, names */
        CHECK(N3RlHolds(13515, 13515) && !N3RlHolds(13515, 39165) && !N3RlHolds(0, 0));
        CHECK(N3RlMatchesHome(13515, 13515) && N3RlMatchesHome(14866, 13515) && !N3RlMatchesHome(14867, 13515) && !N3RlMatchesHome(13515, 0));
        int named = 1;
        for (int w = 0; w < N3RL_N; ++w) named &= N3RlWhyName(w)[0] != '?';
        CHECK(named && !strcmp(N3RlWhyName(-1), "?") && !strcmp(N3RlWhyName(N3RL_N), "?"));
    }
    printf("rush_reallevel_test: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
