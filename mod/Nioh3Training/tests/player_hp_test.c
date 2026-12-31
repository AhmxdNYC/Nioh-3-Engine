// user #14150 / #14267: Infinite health decision (player_hp.h), offline.
#include <stdint.h>
#include <stdio.h>
#undef NDEBUG
#include <assert.h>
#include "../../training/player/player_hp.h"
int main(void) {
    const uint64_t M = 2658;
    // ON (+ session NoDeath): any lost HP is refilled at once, never 'beaten'
    assert(PhDecide(1, 1, 0, 0, M, M) == PH_NONE);
    assert(PhDecide(1, 1, 0, 0, M - 1, M) == PH_REFILL);
    assert(PhDecide(1, 1, 0, 0, 1, M) == PH_REFILL);   // NoDeath clamp (HP 1) = refill, not a respawn
    assert(PhDecide(1, 1, 0, 0, 0, M) == PH_REFILL);
    // 2.0.16-test5 Boss Rush replay (Mods/Training/Nioh3Training.log 00:36:51.762 .. 00:36:54.216): boss hits x2.60 = 866, 718, 671, 588 on
    // HP 2658. Logged CantDie 0 (00:34:36.491 'PlayerCantDie 0', 00:36:54.216 'CantDie 0, NoDeath 1'): HP 2658 -> 1792 -> 1074 -> 403 -> 1
    // (NoDeath floor) -> beaten. With Infinite health ON (1) every one of those hits is cut to 0 at the hit (329890) and at the HP-damage
    // entry (787268), so HP never leaves 2658 and the run can never see 'beaten'; Can't die (2) lands them but never kills.
    {
        const int hits[4] = {866, 718, 671, 588};
        int64_t hp = (int64_t)M, hp2 = (int64_t)M;
        for (int i = 0; i < 4; ++i) {
            assert(PhDamageCut(1, 1, 1, hits[i]) == 0);  // ON: nothing lands
            hp -= PhDamageCut(1, 1, 1, hits[i]);
            assert(PhDecide(1, 1, 0, 0, (uint64_t)hp, M) == PH_NONE);
            uint64_t pre = 0; const int d = PhSurviveHit((uint64_t)hp2, M, hits[i], &pre);  // Can't die: 2658 -> 1792 -> 1074 -> full, -671 -> 1399
            if (pre) hp2 = (int64_t)pre;
            hp2 -= d;
            assert(d == hits[i] && !PhLow((uint64_t)hp2, M) && PhDecide(PH_CANTDIE, 1, 0, 0, (uint64_t)hp2, M) == PH_NONE);  // each hit in full
        }
        assert(hp == (int64_t)M && hp2 == 1399 && PhDecide(PH_CANTDIE, 1, 0, 0, 1, M) == PH_REFILL);
        assert(PhDamageCut(0, 1, 1, 588) == 588);  // OFF: stock damage, untouched
        assert(PhDamageCut(1, 1, 0, 588) == 588);  // ON never touches a hit on someone else (the boss)
        assert(PhDecide(0, 1, 0, 0, 1, M) == PH_BEATEN);  // OFF at the NoDeath floor: the test5 'beaten'
    }
    // OFF: damage stays; the floor (NoDeath keeps 1 HP; <= 1 % of max) = beaten -> respawn in the arena
    assert(PhDecide(0, 1, 0, 0, M - 500, M) == PH_NONE);
    assert(PhDecide(0, 1, 0, 0, 27, M) == PH_NONE);     // 27 > 1 % of 2658
    assert(PhDecide(0, 1, 0, 0, 26, M) == PH_BEATEN);
    assert(PhDecide(0, 1, 0, 0, 1, M) == PH_BEATEN);    // 19:44:51 'player beaten (HP 1 / 2658)'
    assert(PhDecide(0, 1, 0, 0, 0, M) == PH_BEATEN);
    // already beaten / lost / unreadable max: nothing new
    assert(PhDecide(0, 1, 1, 0, 1, M) == PH_NONE && PhDecide(0, 1, 0, 1, 1, M) == PH_NONE && PhDecide(1, 1, 0, 0, 1, 0) == PH_NONE);
    // ON without native NoDeath: still a refill, never a defeat (the old floor rule let Yamagata end the round)
    assert(PhDecide(1, 0, 0, 0, M - 1, M) == PH_REFILL && PhDecide(1, 0, 0, 0, 1, M) == PH_REFILL && PhDecide(1, 0, 0, 0, 0, M) == PH_REFILL);
    // user #22918: damage cut (any session) + Boss Match refill of a living player
    assert(PhDamageCut(1, 1, 1, 4000) == 0 /* one-hit lethal damage never lands */ && PhDamageCut(1, 1, 0, 4000) == 4000 /* boss HP untouched */ && PhDamageCut(0, 1, 1, 4000) == 4000 && PhDamageCut(1, 0, 1, 4000) == 4000 && PhDamageCut(1, 1, 1, -5) == -5);
    assert(PhMatchRefill(1, 1, M - 1, M) && PhMatchRefill(1, 1, 1, M) && PhMatchRefill(1, 1, 0, M) /* 0 HP is refilled on the next tick */ && !PhMatchRefill(1, 1, M, M) && !PhMatchRefill(0, 1, 5, M) && !PhMatchRefill(1, 0, 5, M) && !PhMatchRefill(1, 1, 5, 0));
    // human 2026-12-05: Can't die (2): the HP you lose stays lost until the game's low band, then it refills
    assert(PhDecide(2, 1, 0, 0, M - 500, M) == PH_NONE && PhDecide(2, 1, 0, 0, 800, M) == PH_NONE && PhDecide(2, 1, 0, 0, 797, M) == PH_REFILL && PhDecide(2, 0, 0, 0, 0, M) == PH_REFILL);
    assert(!PhMatchRefill(2, 1, M - 500, M) && PhMatchRefill(2, 1, 1, M) && PhMatchRefill(2, 1, 0, M));
    // the hit as the game's lethal decision may see it (PhSurviveHit): never lethal, never down to its low band (<= 30 %)
    assert(PhLow(300, 1000) && !PhLow(301, 1000) && !PhLow(5, 0));
    {
        uint64_t pre = 9;
        assert(PhSurviveHit(1000, 1000, 300, &pre) == 300 && pre == 0);       // 70 % left: ordinary, untouched
        assert(PhSurviveHit(1000, 1000, 700, &pre) == 650 && pre == 0);       // would end in the low band: 35 % left
        assert(PhSurviveHit(1000, 1000, 5000, &pre) == 650 && pre == 0);      // a one-shot
        assert(PhSurviveHit(1440, 4113, 5195, &pre) == 2673 && pre == 4113);  // public v2.0.28's Nue report: full HP first, then not lethal
        assert(PhSurviveHit(4113, 4113, 3265, &pre) == 2673 && pre == 0);
        assert(PhSurviveHit(2000, 4179, 900, &pre) == 900 && pre == 4179);    // 1100 left = 26 %: full HP first, the hit as it is
        assert(PhSurviveHit(2000, 4179, 700, &pre) == 700 && pre == 0);       // 31 % left: ordinary
        assert(PhSurviveHit(0, 1000, 50, &pre) == 50 && pre == 1000);
        assert(PhSurviveHit(1000, 1000, -5, &pre) == -5 && pre == 0 && PhSurviveHit(1000, 1000, 0, &pre) == 0);  // heals / nothing
        assert(PhSurviveHit(1000, 0, 5000, &pre) == 999 && pre == 0 && PhSurviveHit(1, 0, 50, &pre) == 0 && PhSurviveHit(0, 0, 50, &pre) == 0 && PhSurviveHit(2000, 1000, 50, &pre) == 50);
        assert(PhSurviveHit(2, 2, 5, &pre) == 1 && pre == 0);
        for (uint64_t m = 2; m < 6000; m += 7) for (uint64_t c = 0; c <= m; c += 1 + m / 9) for (int d = 1; d < 9000; d += 311) {
            const int got = PhSurviveHit(c, m, d, &pre); const uint64_t from = pre ? pre : c;
            assert(got >= 0 && got <= d && (uint64_t)got < from);  // never lethal, never more than the hit
            assert(m < 10 || !PhLow(from - (uint64_t)got, m));
        }
    }
    // the key: anything on goes off, off goes to the last mode
    assert(PhKeyNext(0, 0) == PH_CANTDIE && PhKeyNext(PH_CANTDIE, 0) == 0 && PhKeyNext(1, 0) == 0 && PhKeyNext(0, 1) == 1 && PhKeyNext(0, PH_CANTDIE) == PH_CANTDIE);
    // human 2026-12-18 Can't die everywhere: the mode the hooks use, and when the key may toggle
    assert(PhEffMode(2, 0, 0) == 2 && PhEffMode(2, 1, 0) == 0 /* online, no session: off */ && PhEffMode(2, -1, 0) == 0 /* unknown = fail closed */);
    assert(PhEffMode(2, 1, 1) == 2 /* in a session: unchanged */ && PhEffMode(1, 1, 0) == 1 /* Infinite health unchanged */ && PhEffMode(0, 1, 0) == 0);
    assert(PhCantDieKeyOk(1, 0, 0, 1) /* session: always (old) */ && PhCantDieKeyOk(0, 1, 1, 0) /* field, offline */);
    assert(!PhCantDieKeyOk(0, 0, 1, 0) /* CantDieEverywhere 0 */ && !PhCantDieKeyOk(0, 1, 0, 0) /* no player */ && !PhCantDieKeyOk(0, 1, 1, 1) && !PhCantDieKeyOk(0, 1, 1, -1));
    puts("PASS: infinite health ON refills any lost HP (never beaten); OFF keeps damage and respawns at the HP floor (#14267)");
    return 0;
}
