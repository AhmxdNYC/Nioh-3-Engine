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
    // entry (787268), so HP never leaves 2658 and the run can never see 'beaten'; Can't die (2) lands them but never the last HP.
    {
        const int hits[4] = {866, 718, 671, 588};
        int64_t hp = (int64_t)M, hp2 = (int64_t)M;
        for (int i = 0; i < 4; ++i) {
            assert(PhDamageCut(1, 1, 1, hits[i]) == 0 && PhDamageMode(1, hp, hits[i]) == 0);  // ON: nothing lands
            hp -= PhDamageMode(1, hp, hits[i]);
            assert(PhDecide(1, 1, 0, 0, (uint64_t)hp, M) == PH_NONE);
            // human 2026-12-20 Can't die: 2658 -> 1792 (67 %) -> 1074 (40 %), then 671 would end at 403 (15 %, the game's low band <= 30 %):
            // HP is set to 2658 first and the hit lands from there (1987); 588 -> 1399 (53 %). Never 0, never <= 30 % after a hit.
            uint64_t pre = 0; const int d = PhCantDieHit((uint64_t)hp2, M, hits[i], &pre);
            if (pre) hp2 = (int64_t)pre;
            hp2 -= d;
            assert(d == hits[i] /* the hit itself is never cut here */ && !PhLow((uint64_t)hp2, M) && PhDecide(PH_CANTDIE, 1, 0, 0, (uint64_t)hp2, M) == PH_NONE);
            assert(i == 2 ? pre == M : pre == 0);
        }
        assert(hp == (int64_t)M && hp2 == 1399 && PhDecide(PH_CANTDIE, 1, 0, 0, 1, M) == PH_REFILL);
        assert(PhDamageCut(0, 1, 1, 588) == 588 && PhDamageMode(0, 403, 588) == 588);  // OFF: stock damage, untouched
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
    // human 2026-12-05: Can't die (2): normal damage, a lethal hit leaves 1 HP, refill only at the floor
    assert(PhDamageMode(2, 1000, 300) == 300 && PhDamageMode(2, 1000, 1000) == 999 && PhDamageMode(2, 1000, 5000) == 999 && PhDamageMode(2, 1, 50) == 0 && PhDamageMode(2, 0, 50) == 0);
    assert(PhDamageMode(1, 1000, 300) == 0 && PhDamageMode(0, 1000, 5000) == 5000 && PhDamageMode(2, 1000, -5) == -5);
    // human 2026-12-20: Can't die refills in the game's low band (18868C: cur * 100 / max <= 30), not only at the floor
    assert(PhDecide(2, 1, 0, 0, M - 500, M) == PH_NONE && PhDecide(2, 1, 0, 0, 798, M) == PH_NONE /* 30.02 % */ && PhDecide(2, 1, 0, 0, 797, M) == PH_REFILL /* 29.98 % */);
    assert(PhDecide(2, 1, 0, 0, 27, M) == PH_REFILL && PhDecide(2, 1, 0, 0, 1, M) == PH_REFILL && PhDecide(2, 0, 0, 0, 0, M) == PH_REFILL);
    assert(!PhMatchRefill(2, 1, M - 500, M) && PhMatchRefill(2, 1, 797, M) && PhMatchRefill(2, 1, 1, M) && PhMatchRefill(2, 1, 0, M));
    assert(PhLow(300, 1000) && !PhLow(301, 1000) && !PhLow(5, 0));
    {   // PhCantDieHit: lethal / low-band hits land from full HP, capped to leave 35 %; ordinary hits untouched; bad max = old 'leave 1 HP'
        uint64_t pre = 9;
        assert(PhCantDieHit(1000, 1000, 300, &pre) == 300 && pre == 0);           // 70 % left: ordinary
        assert(PhCantDieHit(1000, 1000, 700, &pre) == 650 && pre == 0);           // 30 % would be low: capped at 35 % left
        assert(PhCantDieHit(1000, 1000, 5000, &pre) == 650 && pre == 0);          // one-shot: lands as 650 from full
        assert(PhCantDieHit(470, 4179, 5077, &pre) == 2716 && pre == 4179);       // 2026-12-18 14:13:44 'hit of 5077 cut to 469': now 4179 -> 1463 (35 %)
        assert(PhCantDieHit(1972, 4179, 6600, &pre) == 2716 && pre == 4179);      // 14:14:34 'hit of 6600 cut to 1971'
        assert(PhCantDieHit(2000, 4179, 900, &pre) == 900 && pre == 4179);        // 1100 left = 26 %: full first, lands as 900 (78 % left)
        assert(PhCantDieHit(2000, 4179, 700, &pre) == 700 && pre == 0);           // 1300 left = 31 %: ordinary
        assert(PhCantDieHit(0, 1000, 50, &pre) == 50 && pre == 1000);             // already at 0 (missed hook): full first
        // 2026-12-20 11:18 Nue (3rd report): the same plan now runs at the game's lethal check 930C31 (NfCantDiePre), so the raw hit the game
        // compares with the HP is already non-lethal there: 5195 on 1440 / 4113 -> HP 4113, damage 2673 < 4113 (no death fall 0x2760 / 10084)
        assert(PhCantDieHit(1440, 4113, 5195, &pre) == 2673 && pre == 4113 && (uint64_t)2673 < pre);
        assert(PhCantDieHit(4113, 4113, 3265, &pre) == 2673 && pre == 0);         // save #1: from full, ends at 35 %
        assert(PhCantDieHit(1000, 1000, -5, &pre) == -5 && pre == 0 && PhCantDieHit(1000, 1000, 0, &pre) == 0);  // heals / zero untouched
        assert(PhCantDieHit(1000, 0, 5000, &pre) == 999 && pre == 0 && PhCantDieHit(1, 0, 50, &pre) == 0 && PhCantDieHit(2000, 1000, 50, &pre) == 50);
        assert(PhCantDieHit(2, 2, 5, &pre) == 1 && pre == 0);                    // tiny max: reserve 1, lands as 1
    }
    // human 2026-12-18 Can't die everywhere: the mode the hooks use, and when the key may toggle
    assert(PhEffMode(2, 0, 0) == 2 && PhEffMode(2, 1, 0) == 0 /* online, no session: off */ && PhEffMode(2, -1, 0) == 0 /* unknown = fail closed */);
    assert(PhEffMode(2, 1, 1) == 2 /* in a session: unchanged */ && PhEffMode(1, 1, 0) == 0 /* 2026-12-20 Infinite health also paused online outside a session */ && PhEffMode(1, 1, 1) == 1 && PhEffMode(0, 1, 0) == 0);
    assert(PhCantDieKeyOk(1, 0, 0, 1) /* session: always (old) */ && PhCantDieKeyOk(0, 1, 1, 0) /* field, offline */);
    assert(!PhCantDieKeyOk(0, 0, 1, 0) /* CantDieEverywhere 0 */ && !PhCantDieKeyOk(0, 1, 0, 0) /* no player */ && !PhCantDieKeyOk(0, 1, 1, 1) && !PhCantDieKeyOk(0, 1, 1, -1));
    puts("PASS: infinite health ON refills any lost HP (never beaten); OFF keeps damage and respawns at the HP floor (#14267); Can't die never leaves the player in the low-HP band (2026-12-20)");
    return 0;
}
