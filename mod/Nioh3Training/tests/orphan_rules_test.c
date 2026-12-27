// user 2026-12-25: Rodrigo (R4A21, chr 478923) Boss Match round boss missed by the spawn watch, offline.
#include <stdint.h>
#include <stdio.h>
#undef NDEBUG
#include <assert.h>
#include "../../training/orphan_rules.h"
int main(void) {
    const uint32_t ROD = 478923;  // [actor+0] 0x0074ECB0 >> 4 in the 2026-12-25 log
    // the 10:18:42 case: actor 000001B1922D6580 by handle 208A8F02, alive, untracked, full HP -> taken back
    assert(OrphanAdoptOk(1, 0, 0, 0, ROD, ROD, 492484, 492484));
    // later rounds: the same orphan with falling HP (208014 .. 179679) -> still taken back (then despawned by the reset)
    assert(OrphanAdoptOk(1, 0, 0, 0, ROD, ROD, 179679, 492484));
    assert(OrphanAdoptOk(1, 0, 0, 0, 0, ROD, 179679, 492484));     // chr unreadable: the handle decides
    assert(OrphanAdoptOk(1, 0, 0, 0, ROD, 0, 179679, 492484));     // session chr unknown
    assert(!OrphanAdoptOk(0, 0, 0, 0, ROD, ROD, 1, 1));            // no actor for the handle
    assert(!OrphanAdoptOk(1, 1, 0, 0, ROD, ROD, 1, 1));            // already tracked (normal round: SLOT A at +16 ms)
    assert(!OrphanAdoptOk(1, 0, 1, 0, ROD, ROD, 1, 1));            // the last round's boss waiting for its R4A21 delete
    assert(!OrphanAdoptOk(1, 0, 0, 1, ROD, ROD, 1, 1));            // the player
    assert(!OrphanAdoptOk(1, 0, 0, 0, 311642, ROD, 1, 1));         // another character on the same owner handle
    assert(!OrphanAdoptOk(1, 0, 0, 0, ROD, ROD, 0, 492484));       // dead
    assert(!OrphanAdoptOk(1, 0, 0, 0, ROD, ROD, 5, 0));            // HP unreadable
    // spawn watch: the snapshot rule first (normal adoption at +15..17 ms), the handle lookup from 100 ms
    assert(!OrphanWatchFallbackDue(0) && !OrphanWatchFallbackDue(17) && !OrphanWatchFallbackDue(99));
    assert(OrphanWatchFallbackDue(100) && OrphanWatchFallbackDue(2900));
    // double reset 10:18:40.562 -> .597 (35 ms): ignored; a real loss later starts the next round
    assert(RetryGraceIgnore(0, 35, 1));
    assert(RetryGraceIgnore(0, 0, 1));
    assert(!RetryGraceIgnore(0, 500, 1));
    assert(!RetryGraceIgnore(0, 2653, 1));   // 10:16:42.826 round 206: beaten 2.6 s into the round = real
    assert(!RetryGraceIgnore(1, 35, 1));     // already beaten: the reset path owns it
    assert(!RetryGraceIgnore(0, 35, 0));     // round 1 (no reset before it)
    puts("orphan_rules_test: ok");
    return 0;
}
