// trips_ready_calc.h - is the arena around the player there: when a cover may lift after a change of place. Pure: tests/trips_ahead_test.c.
// The game's own loading screen waits for every loaded cell (gate G8: set up, no placeable load in flight). In the open world that may never come, so
// only what stands within AR_NEAR of the landing point counts. A number that does not move any more is taken as it is, and there is an upper limit.
// "Nothing is missing" is true as well while the game has not even listed the pieces yet (12-25, 22:55: lifted after 1.2 s with 0 pieces nearby, 5 s later there were
// 2380 and none of them loaded). So pieces must be known nearby, some of them loaded, and the list must not grow any more; a place that has none waits AR_BARE_MS.
#pragma once
#include <stdint.h>
#include <string.h>
#define AR_NEAR 15000.0f  // cm around the landing point; a piece counts from its edge, so large ground further away counts too
enum { AR_QUIET_MS = 500, AR_CALM_MS = 250, AR_COMING_MS = 1500, AR_STUCK_MS = 6000, AR_BARE_MS = 10000, AR_MAX_MS = 20000, AR_COUNT_MS = 100 };  // calm: nothing was missing at any time; coming: a cell asked for has no record yet
enum { AR_WAIT = 0, AR_READY, AR_STUCK, AR_LATE, AR_BARE };
typedef struct { int read, unset, near_, all, there, known, loaded, coming; } ArNow;  // unset: cells that are not set up; near_ / all: placeables on their way; there: nearby and loaded (only when asked for)
// known / loaded: every piece nearby that is in a list / those loaded; coming: cells without a record (trips_ready.h ArCount)
typedef struct { uint32_t t0, tQuiet, tMove, tLast, tCount, msCells, msNear, msMore, msBare; int seen; ArNow last; } ArWait;  // ms..: how long it was waited for cells, for pieces nearby, for loads elsewhere that still became more
static inline void ArStart(ArWait* w, uint32_t now) { memset(w, 0, sizeof *w); w->t0 = w->tMove = w->tLast = now; }
static inline int ArStep(ArWait* w, uint32_t now, const ArNow* n) {
    const int missing = !n->read || n->unset || n->near_, bare = n->known <= 0 || n->loaded <= 0;
    const int more = now != w->t0 && (n->all > w->last.all || n->known > w->last.known || n->loaded > w->last.loaded + n->known / 50);  // more: the loads of the new place are only beginning, those nearby may be next
    const uint32_t dt = now - w->tLast; w->tLast = now;
    if (n->unset || !n->read) w->msCells += dt; else if (n->near_) w->msNear += dt; else if (more) w->msMore += dt; else if (bare) w->msBare += dt;
    if (n->read != w->last.read || n->unset != w->last.unset || n->near_ != w->last.near_ || n->all != w->last.all) w->tMove = now;
    w->last = *n;
    if (missing || more || bare) { w->seen = 1; w->tQuiet = 0; }
    else {
        if (!w->tQuiet) w->tQuiet = now | 1u;
        if ((int32_t)(now - w->tQuiet) >= (n->coming ? AR_COMING_MS : w->seen ? AR_QUIET_MS : AR_CALM_MS)) return AR_READY;
    }
    if (now - w->t0 >= AR_MAX_MS) return AR_LATE;
    if (bare && !missing && !n->all && now - w->t0 >= AR_BARE_MS) return AR_BARE;
    return missing && !(bare && n->read) && now - w->tMove >= AR_STUCK_MS ? AR_STUCK : AR_WAIT;
}
// Whose place is a cell looked at from: the one ahead only when nothing of the cell is within AR_KEEP of the player (what he sees stays as it is)
#define AR_KEEP 25000.0f
static inline int ArAheadOnly(float gapPlayer, float gapAhead) { return gapPlayer > AR_KEEP && gapAhead < AR_NEAR; }
static inline const char* ArWord(int r) { return r == AR_READY ? "all there" : r == AR_STUCK ? "the rest does not move any more" : r == AR_LATE ? "the time limit" : r == AR_BARE ? "nothing to be seen is known here, not waited for any longer" : "not waited for"; }
