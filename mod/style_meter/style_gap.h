// human 2026-11-29: Gap Closer! An ATTACK used to close the distance: an attack (a move that opens a hit window; a chained martial art is one
// use) started GapCloserFarCm (5 m) or more from the nearest boss, and then either
//   - that attack lands, or
//   - it missed and the very next attack starts within GapCloserFollowMs (0.3 s) of its end and lands (no dodge / i-frames in between),
// within GapCloserMs of the closing attack's start, with the boss GapCloserClosedCm or more closer than when it started (a ranged hit from
// far away does not close the gap). The landing move scores GapCloserPct (x2) on its own points (like the Jump Dodge! air bonus).
// human 2026-11-29 (DoP 17:03:22): a dodge forward then an attack started up close is NOT one, and neither is running in: the closing move
// itself must be an attack (it opened a hit window).
// human 2026-11-30: the PLAYER must close the gap. A boss rushing in while the player happens to be attacking is not one: the player's own
// movement since the closing attack started must bring them GapCloserClosedCm closer to where the boss is now (the boss's own movement
// does not count). No player / boss position = not one.
// Pure (no game access); tests/style_gap_test.c. Glue: style_meter_game.h.
#ifndef STYLE_GAP_H
#define STYLE_GAP_H
#include <stdint.h>
#include <math.h>

#define SM_GAP_FAR_CM 500     // [StyleMeter] GapCloserFarCm: the closing attack starts this far or farther from the nearest boss
#define SM_GAP_CLOSED_CM 250  // [StyleMeter] GapCloserClosedCm: the player's own movement must have closed this much by the hit
#define SM_GAP_MS 2000        // [StyleMeter] GapCloserMs: the hit must land within this many ms of the closing attack's start
#define SM_GAP_FOLLOW_MS 300  // [StyleMeter] GapCloserFollowMs: a missed closing attack: the next attack must start this soon after it ends
#define SM_GAP_PCT 200        // [StyleMeter] GapCloserPct: the landing move's own points at this % (100 = off)

typedef struct { int on, farCm, closedCm, ms, followMs, pct; } SmGapCfg;
typedef struct {
    uint64_t use; double t0; float cm0; int atk;  // the current use: start time / distance at its start (-1 unknown) / it opened a hit window
    float p0[2]; int p0Ok;                        // the player's position (x, z cm) at the current use's start
    uint64_t pUse; double pT0, pEnd; float pCm0; int pOk, pBroken;  // the last missed far attack (the closer) / its end / a dodge since
    float pP0[2]; int pP0Ok;                      // the player's position at the closer's start
    uint64_t cand; int candPaid;                  // the use whose points are doubled / it scored once
    uint32_t n;                                   // Gap Closer! moves paid
    float lastCm0; double lastAgo;                // the paid one: distance at the closer's start / ms from it (log)
    float lastMoveCm;                             // the last landing checked: how much closer the player's own movement got (log; -1 unknown)
    int bossClosed;                               // the last landing: the gap closed but mostly by the boss moving in (log; not paid)
} SmGap;

static inline void SmGapCfgDefaults(SmGapCfg* c) { c->on = 1; c->farCm = SM_GAP_FAR_CM; c->closedCm = SM_GAP_CLOSED_CM; c->ms = SM_GAP_MS; c->followMs = SM_GAP_FOLLOW_MS; c->pct = SM_GAP_PCT; }
static inline void SmGapReset(SmGap* g) { const uint32_t n = g->n; *g = (SmGap){0}; g->n = n; }
// How much closer the player's own movement from p0 to pl got them to the boss at b (cm; the boss's movement is left out).
static inline float SmGapApproach(const float* p0, const float* pl, const float* b) {
    const float ax = p0[0] - b[0], az = p0[1] - b[1], cx = pl[0] - b[0], cz = pl[1] - b[1];
    return sqrtf(ax * ax + az * az) - sqrtf(cx * cx + cz * cz);
}

// Once per tick. use = the player's move use (0 = none), atk = the player's current move opened a hit window, ifr = the player has
// i-frames, distCm = nearest boss (-1 = unknown), pl / boss = the player's and that boss's positions (x, z cm; NULL = unknown),
// landed = the player's hit(s) landed (or were blocked) this tick. Returns 1 when this
// tick's hits made `use` the Gap Closer! move (SmGapPct is then > 100 for it).
static inline int SmGapStep(SmGap* g, const SmGapCfg* c, double t, uint64_t use, int atk, int ifr, float distCm, const float* pl, const float* boss, int landed) {
    if (!c->on || c->pct <= 100) { SmGapReset(g); return 0; }
    if (g->cand && use != g->cand) g->cand = 0;  // the doubled use ended
    if (use != g->use) {
        // the use that ended: a far attack that did not land becomes the closer; anything else between keeps / drops it below
        if (g->use && g->atk && g->cm0 >= (float)c->farCm && g->use != g->cand) { g->pUse = g->use; g->pT0 = g->t0; g->pEnd = t; g->pCm0 = g->cm0; g->pOk = 1; g->pBroken = 0; g->pP0[0] = g->p0[0]; g->pP0[1] = g->p0[1]; g->pP0Ok = g->p0Ok; }
        else if (g->pOk && g->use && g->use != g->pUse && g->atk) g->pOk = 0;  // another attack came in between (it missed): too late
        g->use = use; g->t0 = t; g->cm0 = distCm; g->atk = 0; g->p0Ok = pl != 0; if (pl) { g->p0[0] = pl[0]; g->p0[1] = pl[1]; }
    }
    if (use && atk) g->atk = 1;
    if (g->pOk && use != g->pUse && ifr && !atk) g->pBroken = 1;  // a dodge after the closer
    if (g->pOk && t - g->pT0 > (double)c->ms) g->pOk = 0;
    if (!landed || !use || g->cand == use) return 0;
    int pay = 0; float from = -1.f; double t0 = 0; const float* p0 = 0;
    if (g->cm0 >= (float)c->farCm && t - g->t0 <= (double)c->ms) { from = g->cm0; t0 = g->t0; p0 = g->p0Ok ? g->p0 : 0; }  // the closing attack itself landed
    else if (g->pOk && !g->pBroken && g->t0 - g->pEnd <= (double)c->followMs) { from = g->pCm0; t0 = g->pT0; p0 = g->pP0Ok ? g->pP0 : 0; }  // the attack right after it
    g->lastMoveCm = from >= 0.f && p0 && pl && boss ? SmGapApproach(p0, pl, boss) : -1.f;
    if (from >= 0.f && distCm >= 0.f && g->lastMoveCm >= (float)c->closedCm && t - t0 <= (double)c->ms) pay = 1;  // the player moved in
    g->bossClosed = !pay && from >= 0.f && distCm >= 0.f && from - distCm >= (float)c->closedCm && t - t0 <= (double)c->ms;
    g->pOk = 0;
    if (!pay) { g->cand = 0; g->cm0 = -1.f; return 0; }  // this use landed without closing a gap: its later hits are not one either
    g->cand = use; g->candPaid = 0; g->lastCm0 = from; g->lastAgo = t - t0; return 1;
}
static inline int SmGapPct(const SmGap* g, const SmGapCfg* c, uint64_t use) { return c->on && g->cand && use == g->cand ? c->pct : 100; }
static inline void SmGapPaid(SmGap* g) { if (!g->candPaid) { g->candPaid = 1; g->n++; } }
#endif
