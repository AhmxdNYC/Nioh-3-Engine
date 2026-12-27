// user 2026-12-25 (Rodrigo Boss Match log 10:18:42): a round's respawned boss can be missed by the spawn watch (WatchTick: no
// 'SLOT A =' / 'SPAWN actor #0' line, the watch ended without its 3 s timeout line). That boss then lives on untracked: no slot (Shift + 1
// 'No Training boss'), never despawned or refilled on the next round reset (its HP kept falling round after round), and every later
// CreateDynamic of the same owner handle produced no new actor. These pure rules decide when such an orphan is taken back. Offline-tested
// (tests/orphan_rules_test.c).
#ifndef N3T_ORPHAN_RULES_H
#define N3T_ORPHAN_RULES_H
#include <stdint.h>
// chr: [actor+0] >> 4 (0 = unreadable); want: the session boss's character id (0 = unknown).
static int OrphanAdoptOk(int haveActor, int tracked, int deleteQueued, int isPlayer, uint32_t chr, uint32_t want, uint64_t hc, uint64_t hm) {
    if (!haveActor || tracked || deleteQueued || isPlayer) return 0;
    if (want && chr && chr != want) return 0;    // another character that shares the owner handle
    if (!hm || !hc) return 0;                     // dead / unreadable: the existing dead-boss paths own it
    return 1;
}
// The spawn watch's own rule (new actor not in the pre-spawn snapshot) gets this long first; then the handle lookup is used.
#define ORPHAN_WATCH_FALLBACK_MS 100u
static int OrphanWatchFallbackDue(uint32_t sinceSpawnMs) { return sinceSpawnMs >= ORPHAN_WATCH_FALLBACK_MS; }
// A lethal reading this soon after a round reset is the last round's hit still landing (log 10:18:40.562 -> .597: two resets 35 ms apart,
// the 2nd with no boss in the world). The player is refilled instead of starting another round.
#define RETRY_GRACE_MS 500u
static int RetryGraceIgnore(int alreadyBeaten, uint32_t sinceResetMs, int afterRetry) {
    return !alreadyBeaten && afterRetry && sinceResetMs < RETRY_GRACE_MS;
}
#endif
