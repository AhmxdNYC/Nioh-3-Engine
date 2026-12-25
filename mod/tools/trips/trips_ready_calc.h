// trips_ready_calc.h - is the arena around the player there: when a cover may lift after a change of place. Pure: tests/trips_ahead_test.c.
// The game's own loading screen waits for every loaded cell (gate G8: set up, no placeable load in flight). In the open world that may never come, so
// only what stands within AR_NEAR of the landing point counts. A number that does not move any more is taken as it is, and there is an upper limit.
#pragma once
#include <stdint.h>
#include <string.h>
#define AR_NEAR 15000.0f  // cm around the landing point; a piece counts from its edge, so large ground further away counts too
enum { AR_QUIET_MS = 500, AR_CALM_MS = 250, AR_STUCK_MS = 3000, AR_MAX_MS = 15000 };  // calm: nothing was missing at any time
enum { AR_WAIT = 0, AR_READY, AR_STUCK, AR_LATE };
typedef struct { int read, unset, near_, all, there; } ArNow;  // unset: cells that are not set up; near_ / all: placeables on their way; there: nearby and loaded (only when asked for)
typedef struct { uint32_t t0, tQuiet, tMove; int seen; ArNow last; } ArWait;
static inline void ArStart(ArWait* w, uint32_t now) { memset(w, 0, sizeof *w); w->t0 = w->tMove = now; }
static inline int ArStep(ArWait* w, uint32_t now, const ArNow* n) {
    const int missing = !n->read || n->unset || n->near_;
    if (n->read != w->last.read || n->unset != w->last.unset || n->near_ != w->last.near_ || n->all != w->last.all) w->tMove = now;
    w->last = *n;
    if (missing) { w->seen = 1; w->tQuiet = 0; }
    else {
        if (!w->tQuiet) w->tQuiet = now | 1u;
        if ((int32_t)(now - w->tQuiet) >= (w->seen ? AR_QUIET_MS : AR_CALM_MS)) return AR_READY;
    }
    if (now - w->t0 >= AR_MAX_MS) return AR_LATE;
    return missing && now - w->tMove >= AR_STUCK_MS ? AR_STUCK : AR_WAIT;
}
// Whose place is a cell looked at from: the one ahead only when nothing of the cell is within AR_KEEP of the player (what he sees stays as it is)
#define AR_KEEP 25000.0f
static inline int ArAheadOnly(float gapPlayer, float gapAhead) { return gapPlayer > AR_KEEP && gapAhead < AR_NEAR; }
static inline const char* ArWord(int r) { return r == AR_READY ? "all there" : r == AR_STUCK ? "the rest does not move any more" : r == AR_LATE ? "the time limit" : "not waited for"; }
