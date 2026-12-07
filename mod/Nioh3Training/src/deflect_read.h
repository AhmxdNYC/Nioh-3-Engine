// deflect_read.h - PATTERN READ for the enemy deflect (2026-12-05, user design). The deflect is NOT a reflex: a boss deflects only an
// attack it has READ from evidence of the player's own habits:
//   REPEAT   : the same attack act started >= RepeatMin times within RepeatWindowMs (default 3 in 7 s; back to back or broken up).
//   ROTATION : the player's recent attacks are a loop of 2..MaxCycle different acts seen twice in a row within RotWindowMs
//              (e.g. A B C D A B C D -> the next A is predicted); covers the same combo string over and over.
// The attack that starts NOW must be exactly the predicted one; otherwise nothing happens. Only attacks made while a boss was within
// ObserveCm count as evidence (a boss cannot read what you did elsewhere). After a deflect the evidence is cleared (he must read you again).
// Every read is logged with its evidence (acts, count, time span) so it can be checked.
#ifndef DEFLECT_READ_H
#define DEFLECT_READ_H
#include <stdint.h>
enum { DR_HIST = 32, DR_MAXCYC = 6 };
typedef struct { uint32_t act; uint32_t t; } DrEv;
typedef struct { DrEv ev[DR_HIST]; int n; } DrHist;   // oldest first
typedef struct { int repeatMin, repeatWinMs, rotWinMs, maxCycle; } DrCfg;
typedef struct { int kind; int count; int cycle; uint32_t acts[DR_MAXCYC]; uint32_t spanMs; } DrRead;   // kind 0 none, 1 repeat, 2 rotation
enum { DR_NONE = 0, DR_REPEAT = 1, DR_ROTATION = 2 };
static inline void DrClear(DrHist* h) { h->n = 0; }
static inline void DrPush(DrHist* h, uint32_t act, uint32_t t) {
    if (h->n == DR_HIST) { for (int i = 1; i < DR_HIST; ++i) h->ev[i - 1] = h->ev[i]; h->n = DR_HIST - 1; }
    h->ev[h->n].act = act; h->ev[h->n].t = t; ++h->n;
}
// Is the attack 'act' starting at 'now' predicted by the history (which does NOT yet contain it)?
static inline DrRead DrCheck(const DrHist* h, uint32_t act, uint32_t now, const DrCfg* c) {
    DrRead r; r.kind = DR_NONE; r.count = 0; r.cycle = 0; r.spanMs = 0; for (int i = 0; i < DR_MAXCYC; ++i) r.acts[i] = 0;
    // ROTATION first (more specific): the last 2L events inside the window are two identical cycles of L >= 2 acts with >= 2 distinct acts,
    // and the cycle's next act (the first of the cycle) is 'act'
    const int maxL = c->maxCycle < 2 ? 0 : (c->maxCycle > DR_MAXCYC ? DR_MAXCYC : c->maxCycle);
    for (int L = 2; L <= maxL; ++L) {
        if (h->n < 2 * L) break;
        const int s = h->n - 2 * L; if (now - h->ev[s].t > (uint32_t)c->rotWinMs) continue;
        int same = 1, distinct = 0;
        for (int k = 0; k < L && same; ++k) if (h->ev[s + k].act != h->ev[s + L + k].act) same = 0;
        if (!same) continue;
        for (int k = 1; k < L; ++k) if (h->ev[s + k].act != h->ev[s].act) { distinct = 1; break; }
        if (!distinct) continue;   // all the same act = a REPEAT, not a rotation
        if (h->ev[s + L].act != act) continue;   // the loop's next act must be the one starting now
        r.kind = DR_ROTATION; r.cycle = L; r.count = 2; r.spanMs = now - h->ev[s].t;
        for (int k = 0; k < L; ++k) r.acts[k] = h->ev[s + L + k].act;
        return r;
    }
    // REPEAT: >= repeatMin earlier starts of the same act within the window
    int cnt = 0; uint32_t first = now;
    for (int i = h->n - 1; i >= 0; --i) { if (now - h->ev[i].t > (uint32_t)c->repeatWinMs) break; if (h->ev[i].act == act) { ++cnt; first = h->ev[i].t; } }
    if (cnt >= c->repeatMin && c->repeatMin > 0) { r.kind = DR_REPEAT; r.count = cnt; r.acts[0] = act; r.spanMs = now - first; }
    return r;
}
static inline const char* DrKindName(int k) { return k == DR_REPEAT ? "REPEAT" : k == DR_ROTATION ? "ROTATION" : "none"; }
#endif
