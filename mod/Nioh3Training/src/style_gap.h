// human 2026-11-29: Gap Closer! An ATTACK used to close the distance: an attack (a move that opens a hit window; a chained martial art is one
// use) started GapCloserFarCm (5 m) or more from the nearest boss, and then either
//   - that attack lands, or
//   - it missed and the very next attack starts within GapCloserFollowMs (0.3 s) of its end and lands (no dodge / i-frames in between),
// within GapCloserMs of the closing attack's start, with the boss GapCloserClosedCm or more closer than when it started (a ranged hit from
// far away does not close the gap). The landing move scores GapCloserPct (x2) on its own points (like the Jump Dodge! air bonus).
// human 2026-11-29 (DoP 17:03:22): a dodge forward then an attack started up close is NOT one, and neither is running in: the closing move
// itself must be an attack (it opened a hit window).
// Pure (no game access); tests/style_gap_test.c. Glue: style_meter_game.h.
#ifndef STYLE_GAP_H
#define STYLE_GAP_H
#include <stdint.h>

#define SM_GAP_FAR_CM 500     // [StyleMeter] GapCloserFarCm: the closing attack starts this far or farther from the nearest boss
#define SM_GAP_CLOSED_CM 250  // [StyleMeter] GapCloserClosedCm: the distance must have dropped this much by the hit
#define SM_GAP_MS 2000        // [StyleMeter] GapCloserMs: the hit must land within this many ms of the closing attack's start
#define SM_GAP_FOLLOW_MS 300  // [StyleMeter] GapCloserFollowMs: a missed closing attack: the next attack must start this soon after it ends
#define SM_GAP_PCT 200        // [StyleMeter] GapCloserPct: the landing move's own points at this % (100 = off)

typedef struct { int on, farCm, closedCm, ms, followMs, pct; } SmGapCfg;
typedef struct {
    uint64_t use; double t0; float cm0; int atk;  // the current use: start time / distance at its start (-1 unknown) / it opened a hit window
    uint64_t pUse; double pT0, pEnd; float pCm0; int pOk, pBroken;  // the last missed far attack (the closer) / its end / a dodge since
    uint64_t cand; int candPaid;                  // the use whose points are doubled / it scored once
    uint32_t n;                                   // Gap Closer! moves paid
    float lastCm0; double lastAgo;                // the paid one: distance at the closer's start / ms from it (log)
} SmGap;

static inline void SmGapCfgDefaults(SmGapCfg* c) { c->on = 1; c->farCm = SM_GAP_FAR_CM; c->closedCm = SM_GAP_CLOSED_CM; c->ms = SM_GAP_MS; c->followMs = SM_GAP_FOLLOW_MS; c->pct = SM_GAP_PCT; }
static inline void SmGapReset(SmGap* g) { const uint32_t n = g->n; *g = (SmGap){0}; g->n = n; }

// Once per tick. use = the player's move use (0 = none), atk = the player's current move opened a hit window, ifr = the player has
// i-frames, distCm = nearest boss (-1 = unknown), landed = the player's hit(s) landed (or were blocked) this tick. Returns 1 when this
// tick's hits made `use` the Gap Closer! move (SmGapPct is then > 100 for it).
static inline int SmGapStep(SmGap* g, const SmGapCfg* c, double t, uint64_t use, int atk, int ifr, float distCm, int landed) {
    if (!c->on || c->pct <= 100) { SmGapReset(g); return 0; }
    if (g->cand && use != g->cand) g->cand = 0;  // the doubled use ended
    if (use != g->use) {
        // the use that ended: a far attack that did not land becomes the closer; anything else between keeps / drops it below
        if (g->use && g->atk && g->cm0 >= (float)c->farCm && g->use != g->cand) { g->pUse = g->use; g->pT0 = g->t0; g->pEnd = t; g->pCm0 = g->cm0; g->pOk = 1; g->pBroken = 0; }
        else if (g->pOk && g->use && g->use != g->pUse && g->atk) g->pOk = 0;  // another attack came in between (it missed): too late
        g->use = use; g->t0 = t; g->cm0 = distCm; g->atk = 0;
    }
    if (use && atk) g->atk = 1;
    if (g->pOk && use != g->pUse && ifr && !atk) g->pBroken = 1;  // a dodge after the closer
    if (g->pOk && t - g->pT0 > (double)c->ms) g->pOk = 0;
    if (!landed || !use || g->cand == use) return 0;
    int pay = 0; float from = -1.f; double t0 = 0;
    if (g->cm0 >= (float)c->farCm && t - g->t0 <= (double)c->ms) { from = g->cm0; t0 = g->t0; }  // the closing attack itself landed
    else if (g->pOk && !g->pBroken && g->t0 - g->pEnd <= (double)c->followMs) { from = g->pCm0; t0 = g->pT0; }  // the attack right after it
    if (from >= 0.f && distCm >= 0.f && from - distCm >= (float)c->closedCm && t - t0 <= (double)c->ms) pay = 1;
    g->pOk = 0;
    if (!pay) { g->cand = 0; g->cm0 = -1.f; return 0; }  // this use landed without closing a gap: its later hits are not one either
    g->cand = use; g->candPaid = 0; g->lastCm0 = from; g->lastAgo = t - t0; return 1;
}
static inline int SmGapPct(const SmGap* g, const SmGapCfg* c, uint64_t use) { return c->on && g->cand && use == g->cand ? c->pct : 100; }
static inline void SmGapPaid(SmGap* g) { if (!g->candPaid) { g->candPaid = 1; g->n++; } }
#endif
