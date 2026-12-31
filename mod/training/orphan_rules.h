// orphan_rules.h - a boss of our session that the spawn watch lost (training_actors.h WatchTick: it ended by an exception or its time) lives on with no
// slot: no key works on him and no round reset removes him. When he is taken back, and when a deadly reading belongs to the round before.
// First made by Zack7214 in public v2.0.30. Test: Nioh3Training/tests/orphan_rules_test.c.
#pragma once
#include <stdint.h>
// chr: the actor's own character (0 = unreadable), want: the session boss's (0 = unknown), hc / hm: his health now and full
static int OrphanAdoptOk(int haveActor, int tracked, int deleteQueued, int isPlayer, uint32_t chr, uint32_t want, uint64_t hc, uint64_t hm) {
    if (!haveActor || tracked || deleteQueued || isPlayer) return 0;
    if (want && chr && chr != want) return 0;  // somebody else with the same handle
    return hm && hc;                           // dead: the paths for a dead boss have him
}
#define RETRY_GRACE_MS 500u  // a deadly reading this soon after a reset is the last round's hit: health back, no further reset
static int RetryGraceIgnore(int alreadyBeaten, uint32_t sinceResetMs, int afterRetry) { return !alreadyBeaten && afterRetry && sinceResetMs < RETRY_GRACE_MS; }
