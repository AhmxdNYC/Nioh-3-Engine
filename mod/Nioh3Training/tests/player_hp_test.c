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
    assert(PhDecide(2, 1, 0, 0, M - 500, M) == PH_NONE && PhDecide(2, 1, 0, 0, 27, M) == PH_NONE && PhDecide(2, 1, 0, 0, 1, M) == PH_REFILL && PhDecide(2, 0, 0, 0, 0, M) == PH_REFILL);
    assert(!PhMatchRefill(2, 1, M - 500, M) && PhMatchRefill(2, 1, 1, M) && PhMatchRefill(2, 1, 0, M));
    // human 2026-12-18 Can't die everywhere: the mode the hooks use, and when the key may toggle
    assert(PhEffMode(2, 0, 0) == 2 && PhEffMode(2, 1, 0) == 0 /* online, no session: off */ && PhEffMode(2, -1, 0) == 0 /* unknown = fail closed */);
    assert(PhEffMode(2, 1, 1) == 2 /* in a session: unchanged */ && PhEffMode(1, 1, 0) == 1 /* Infinite health unchanged */ && PhEffMode(0, 1, 0) == 0);
    assert(PhCantDieKeyOk(1, 0, 0, 1) /* session: always (old) */ && PhCantDieKeyOk(0, 1, 1, 0) /* field, offline */);
    assert(!PhCantDieKeyOk(0, 0, 1, 0) /* CantDieEverywhere 0 */ && !PhCantDieKeyOk(0, 1, 0, 0) /* no player */ && !PhCantDieKeyOk(0, 1, 1, 1) && !PhCantDieKeyOk(0, 1, 1, -1));
    puts("PASS: infinite health ON refills any lost HP (never beaten); OFF keeps damage and respawns at the HP floor (#14267)");
    return 0;
}
