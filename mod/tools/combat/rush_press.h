// rush_press.h - Boss Rush, Demon and Nightmare: he does not stand about, and his red attacks may be feints (27 December: "the boss needs to be more aggressive", "is there no chance he cancels his red attack?").
// What he begins is always an attack he himself wanted a short while ago (his own choices, also those that were refused), at about the distance he wanted it from. Pure, tested by tests/rush_press_test.c; the game side is in combat_rush.h.
#ifndef RUSH_PRESS_H
#define RUSH_PRESS_H
#include <stdint.h>
#include <string.h>
#include "rush_event.h"
#define N3PR_N 64
#define N3PR_OLD 120000         /* a wish older than this is forgotten, ms */
#define N3PR_NEW 2500           /* wanted just now, ms: likely what he does next */
#define N3PR_SIGN 330           /* the red sign is seen for so long at least, ms */
#define N3PR_CLEAR 250          /* a feint ends so long before the first hit frame, ms */
#define N3PR_REACT 400          /* .. and the first blow of what follows comes no sooner, ms */
typedef struct N3Wish { int id, n, lo, hi, red; uint64_t at; } N3Wish;
typedef struct N3Press {
    N3Wish w[N3PR_N]; int n; uint32_t rnd;
    double free, wait; uint64_t did;                                        // ms he could have attacked and did not; how long he may; when an attack was last begun for him
    uint64_t row; int plan, was; double ran, at;                            // the red attack that runs: a feint (1), given up (-1), done (2); the last red one was a feint; ms since its start; the feint comes at
} N3Press;
static inline int N3PressRoll(N3Press* p, int lo, int hi) { p->rnd = p->rnd * 1664525u + 1013904223u; return hi <= lo ? lo : lo + (int)((p->rnd >> 8) % (uint32_t)(hi - lo + 1)); }
// He wants `id` now, the player is cm away.
static inline void N3PressWish(N3Press* p, int id, int cm, uint64_t now) {
    int i = 0, old = 0; while (i < p->n && p->w[i].id != id) { if (p->w[i].at < p->w[old].at) old = i; ++i; }
    if (i == p->n) { if (p->n < N3PR_N) ++p->n; else i = old; memset(&p->w[i], 0, sizeof p->w[i]); p->w[i].id = id; p->w[i].lo = p->w[i].hi = cm; }
    N3Wish* const w = &p->w[i]; if (now > w->at + 1000 || !w->at) { ++w->n; if (cm < w->lo) w->lo = cm; if (cm > w->hi) w->hi = cm; } w->at = now; }
static inline void N3PressRed(N3Press* p, int id) { for (int i = 0; i < p->n; ++i) if (p->w[i].id == id) p->w[i].red = 1; }
// One of them for now, 0 = none. hit(id) = frames to its first blow at 100 %, 0 = not known, then it is none. pct = the fastest it may run; feint: no red one, its blow not under N3PR_REACT ms, a quick one rather. not = the attack he comes from.
static inline int N3PressPick(N3Press* p, int cm, int not, int pct, int feint, uint64_t now, int (*hit)(int id)) {
    int best = 0, bestGap = 1 << 30, sum = 0, w[N3PR_N];
    for (int i = 0; i < p->n; ++i) { const N3Wish* const x = &p->w[i]; w[i] = 0; const int h = hit(x->id); if (h <= 0 || x->id == not || now > x->at + N3PR_OLD) continue;
        const double ms = h / (pct * 0.0006); if (feint && (x->red || ms < N3PR_REACT)) continue;
        const int gap = cm < x->lo - 80 ? x->lo - 80 - cm : cm > x->hi + 80 ? cm - x->hi - 80 : 0;
        if (gap) { if (gap < bestGap) { bestGap = gap; best = x->id; } continue; }             // too far for all: the one that reaches furthest
        w[i] = (x->n < 6 ? x->n : 6) * (now <= x->at + N3PR_NEW ? 4 : 1); if (feint) w[i] = w[i] * (ms < 650 ? 6 : ms < 900 ? 3 : 1); sum += w[i]; }
    if (!sum) return feint && bestGap > 300 ? 0 : best;
    int r = N3PressRoll(p, 1, sum); for (int i = 0; i < p->n; ++i) if ((r -= w[i]) <= 0 && w[i]) return p->w[i].id; return 0; }
// A red attack begins, its first blow comes in `ms`: a feint? pct = how many of them shall be, never two in a row: after a real one the chance is higher by as much.
static inline int N3FeintPlan(N3Press* p, uint64_t row, double ms, int pct) {
    p->row = row; p->ran = 0; p->plan = 0; const int was = p->was; p->was = 0; if (was || pct <= 0) return 0;
    const int chance = pct >= 50 ? 100 : pct * 100 / (100 - pct); if (N3PressRoll(p, 0, 99) >= chance || ms < N3PR_SIGN + N3PR_CLEAR + 40) return 0;
    double to = ms - N3PR_CLEAR - 20; if (to > 1000) to = 1000; p->at = N3PressRoll(p, N3PR_SIGN, (int)to); return p->plan = 1; }
// Each tick of it: 1 = now. left = ms to its first hit frame; ok = nothing speaks against it at the moment.
static inline int N3FeintNow(N3Press* p, double left, int dt, int ok) {
    if (p->plan != 1) return 0; p->ran += dt; if (left < N3PR_CLEAR) { p->plan = -1; return 0; }
    return p->ran >= p->at && ok; }
static inline void N3FeintDone(N3Press* p) { p->plan = 2; p->was = 1; }
// Each tick: may he attack and does not? 1 = begin one for him. press 1 .. 100. where: 0 = no (a blow, an opening, a reaction), 1 = in his recovery, 2 = he stands, walks or steps.
static inline int N3PressNow(N3Press* p, int press, int where, int dt, uint64_t now) {
    if (press <= 0 || !where) { p->free = 0; p->wait = 0; return 0; }
    if (!(p->wait > 0)) p->wait = (where == 1 ? N3PressRoll(p, 120, 380) : N3PressRoll(p, 60, 240)) + (100 - press) * 12;
    p->free += dt; return p->free >= p->wait && now > p->did + 700; }
static inline void N3PressDid(N3Press* p, uint64_t now) { p->did = now; p->free = 0; p->wait = 0; }
#endif
