// human 2026-12-10: Crouch cancel trainer (Player > "Crouch cancel", off by default). Pure logic, no game access (tests/crouch_cancel_test.c).
// Game glue + panel: crouch_cancel_game.h, fed once per FRAMEPROBE pump tick with the player's action id, the game clock and "this action
// opened a hit window".
// The technique: throw a Summoning Seal (TmtmThrowIds, 0x28FD) and cut it off at once with a crouch (CrouchIds, 0x830 ...), the same rule
// the style meter counts as a crouch cancel (style_tmtm.h), then start the next attack as fast as possible.
// Measured: game frames (60 fps, game time: pauses and hit-stop-free clock of the probe) from the crouch action's first frame to the first
// frame of the next action that opens a hit window (the attack; a whiff counts too, the window is the attack's collision). Fewer is better.
// Actions in between that open no window (stand up, step, crouch walk) do not end the wait; the attack must START within CC_TIMEOUT_MS of the
// crouch (default 1500 ms) or the try counts as "no attack". A new seal throw before any attack starts over without a miss.
#ifndef CROUCH_CANCEL_H
#define CROUCH_CANCEL_H
#include <stdint.h>
#include <stdio.h>
#include "style_tmtm.h"  // SmTmtmCfg: the throw / continue / crouch id lists ([StyleMeter] TmtmThrowIds, CrouchIds, TmtmMaxMs)

#define CC_HIST 5
#define CC_LINES 7
#define CC_TIMEOUT_MS 1500
typedef struct {
    uint32_t act;               // the action seen last tick
    int inThr; double thrT0;    // a throw is running, since
    int waiting; double crouchT;// a crouch cancel happened at crouchT, the attack has not come yet
    double candT; int candOk;   // start of the newest non-crouch action after the crouch (candOk 0 = none yet)
    int last, lastMs, lastMiss, have;  // newest result (frames, ms), 1 = the newest try had no attack
    int best, n, miss; double sumF;    // best frames, measured tries, tries with no attack, sum of frames
    int hist[CC_HIST], nh;      // newest first
    uint32_t tries;             // every crouch cancel seen (measured + missed + restarted)
} CcTrain;
static inline void CcReset(CcTrain* c) { char* p = (char*)c; for (unsigned i = 0; i < sizeof *c; ++i) p[i] = 0; c->best = -1; }
static inline int CcFrames(double ms) { return ms <= 0 ? 0 : (int)(ms * 0.06 + 0.5); }
static inline void CcMiss(CcTrain* c) { c->waiting = 0; c->candOk = 0; c->miss++; c->lastMiss = 1; c->have = 1; }
// Per tick. t = game ms, act = the player's action id (0 = no player / unknown), hits = the current action has opened a hit window.
// Returns 1 on the tick a try is measured, 2 when a try times out with no attack, 0 otherwise.
static inline int CcStep(CcTrain* c, const SmTmtmCfg* cfg, double t, uint32_t act, int hits, int timeoutMs) {
    if (!act) { c->act = 0; c->inThr = 0; if (c->waiting) { c->waiting = 0; c->candOk = 0; } return 0; }  // no player (load, death): drop silently
    if (act != c->act) {
        if (c->inThr) {
            if (t - c->thrT0 <= (double)cfg->maxMs && !SmTmtmIn(cfg->cont, cfg->nCont, act) && SmTmtmIn(cfg->crouch, cfg->nCrouch, act)) {
                c->waiting = 1; c->crouchT = t; c->candOk = 0; c->tries++;
            }
            c->inThr = 0;
        }
        if (SmTmtmIn(cfg->thr, cfg->nThr, act)) { c->inThr = 1; c->thrT0 = t; c->waiting = 0; c->candOk = 0; }  // a new seal: start over
        else if (c->waiting && !SmTmtmIn(cfg->crouch, cfg->nCrouch, act)) {
            if (t - c->crouchT > (double)timeoutMs) { c->act = act; CcMiss(c); return 2; }
            c->candT = t; c->candOk = 1;
        }
        c->act = act;
    }
    if (c->waiting && c->candOk && hits) {
        const double ms = c->candT - c->crouchT; const int f = CcFrames(ms);
        c->waiting = 0; c->candOk = 0;
        c->last = f; c->lastMs = (int)(ms + 0.5); c->lastMiss = 0; c->have = 1;
        if (c->best < 0 || f < c->best) c->best = f;
        c->n++; c->sumF += f;
        for (int i = CC_HIST - 1; i > 0; --i) c->hist[i] = c->hist[i - 1];
        c->hist[0] = f; if (c->nh < CC_HIST) c->nh++;
        return 1;
    }
    if (c->waiting && !c->candOk && t - c->crouchT > (double)timeoutMs) { CcMiss(c); return 2; }
    if (c->waiting && c->candOk && t - c->crouchT > (double)timeoutMs + 1500.0) { CcMiss(c); return 2; }  // that action never opened a window
    return 0;
}
// Panel text. Line 0 = title, 1 = newest result (the panel colours it), then best / average / count / no attack / recent.
static inline void CcLines(const CcTrain* c, char out[CC_LINES][48]) {
    snprintf(out[0], 48, "Crouch cancel%s", c->waiting ? "  ..." : "");
    if (!c->have) snprintf(out[1], 48, "Last     --");
    else if (c->lastMiss) snprintf(out[1], 48, "Last     no attack");
    else snprintf(out[1], 48, "Last     %d f  (%d ms)", c->last, c->lastMs);
    if (c->best < 0) snprintf(out[2], 48, "Best     --"); else snprintf(out[2], 48, "Best     %d f", c->best);
    if (!c->n) snprintf(out[3], 48, "Average  --"); else snprintf(out[3], 48, "Average  %.1f f", c->sumF / c->n);
    snprintf(out[4], 48, "Count    %d", c->n);
    snprintf(out[5], 48, "No atk   %d", c->miss);
    int k = snprintf(out[6], 48, "Recent  ");
    if (!c->nh) snprintf(out[6] + k, 48 - k, " --");
    for (int i = 0; i < c->nh && k < 44; ++i) k += snprintf(out[6] + k, 48 - k, " %d", c->hist[i]);
}
#endif
