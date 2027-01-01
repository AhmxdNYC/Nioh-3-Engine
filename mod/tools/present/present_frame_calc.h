// present_frame_calc.h - pure rules of the Present tool for frames (tests: tests/present_calc_test.c): which stages a Present call
// runs with and without frame generation, whose thread it is, which queue may be used, which calls count as a game frame, and the
// frame rates. The reasons are in the issues named here; the numbers are the ones the overlay has used since 1.7 / 2.0.
#ifndef N3_PRESENT_FRAME_CALC_H
#define N3_PRESENT_FRAME_CALC_H
#include <stdint.h>
#include "../../shared/abi/present_abi.h"

static inline double PrSecs(int64_t ticks, int64_t freq) { return (double)ticks / (double)freq; }

// ---- whose thread presents (GitHub #133, #134) ----
// frames[0..n): return addresses, innermost first. Any address in the game's exe: the game. A walk that reached the thread's start
// (start[]: ntdll, kernel32) without one: a frame-generation pacer. Else not known: treated like the game.
enum { PR_ROLE_UNKNOWN = 0, PR_ROLE_GAME = 1, PR_ROLE_FOREIGN = 2 };
typedef struct { uintptr_t lo, hi; } PrRange;
static inline int32_t PrRole(const uintptr_t* frames, int32_t n, PrRange exe, const PrRange* start, int32_t starts) {
    if (!frames || n <= 0 || exe.hi <= exe.lo) return PR_ROLE_UNKNOWN;
    for (int32_t i = 0; i < n; ++i)
        if (frames[i] >= exe.lo && frames[i] < exe.hi) return PR_ROLE_GAME;
    for (int32_t s = 0; s < starts; ++s)
        if (frames[n - 1] >= start[s].lo && frames[n - 1] < start[s].hi) return PR_ROLE_FOREIGN;
    return PR_ROLE_UNKNOWN;
}

// ---- what one Present call runs ----
// Without frame generation the game's thread presents the DXGI swapchain: every stage runs there. With it (#172664) the game's
// thread calls the proxy's Present once per real frame: the stages run there, and the DXGI Presents that follow (nested in that
// call, or from the presenter's thread) only count; the presenter's also draw, on their own context (#173519). XeSS-FG presents one of
// the two frames from inside the proxy's Present and the other from its presenter: when the first had no drawing yet it gets it there,
// or the overlay is on every second frame only.
typedef struct {
    int32_t depth;         // Present nesting on this thread, this call included (1 = outermost)
    int32_t test;          // DXGI_PRESENT_TEST
    int32_t in_proxy;      // this thread is inside a proxy's Present
    int32_t proxy_ticked;  // ... which ran the stages
    int32_t proxy_undrawn; // ... but left its frame without the drawing (PrDrawsGame)
    uint32_t role;         // N3PR_FF_FSR | N3PR_FF_FOREIGN
    int64_t proxy_tick;    // when a proxy's Present last ran the stages (0 = never)
    int64_t now, freq;
} PrPlanIn;
enum { PR_PLAN_COUNT = 1, PR_PLAN_STAGES = 2, PR_PLAN_FG_DRAW = 4, PR_PLAN_INLINE_DRAW = 8 };
static inline int32_t PrProxyOwns(const PrPlanIn* in) {
    if (in->in_proxy) return in->proxy_ticked != 0;
    return in->role && in->proxy_tick && PrSecs(in->now - in->proxy_tick, in->freq) < 0.5;
}
static inline int32_t PrPlan(const PrPlanIn* in) {
    if (in->depth != 1 || in->test) return 0;
    if (!PrProxyOwns(in)) return PR_PLAN_COUNT | PR_PLAN_STAGES;
    if (in->in_proxy) return PR_PLAN_COUNT | (in->proxy_undrawn ? PR_PLAN_INLINE_DRAW : 0);
    return PR_PLAN_COUNT | (in->role ? PR_PLAN_FG_DRAW : 0);
}
// DRAW on the game's context: not in a proxy's Present while the presenter draws every displayed frame (it would show twice).
static inline int32_t PrDrawsGame(int32_t in_proxy_call, int64_t fg_draw, int64_t now, int64_t freq) {
    return !(in_proxy_call && fg_draw && PrSecs(now - fg_draw, freq) < 0.1);
}

// ---- the queue when the swapchain does not name one (GitHub #133, #215) ----
// Only queues the game submitted to since the last swapchain change (same epoch). A frame-generation presenter may only use its own
// thread's: drawing on the game's queue from there removes the device. 0 = none yet, 1 = this thread's, 2 = another thread's.
static inline int32_t PrPickQueue(int32_t own, uint32_t own_epoch, int32_t any, uint32_t any_epoch, uint32_t epoch, uint32_t role) {
    if (own && own_epoch == epoch) return 1;
    return !role && any && any_epoch == epoch ? 2 : 0;
}

// ---- one game frame, counted once (#292) ----
// A frame can reach the site through the proxy and through the DXGI swapchain. A call from the other source than this thread's
// last one, less than half a frame later (at most 50 ms, 4 ms while no frame time is known), is the same frame.
typedef struct { int32_t src; int64_t last, interval; } PrFeed;  // per presenting thread; src 0 = none, 1 = DXGI, 2 = proxy
static inline int32_t PrFeedTake(PrFeed* s, int32_t src, int64_t now, int64_t freq) {
    if (s->src && s->src != src) {
        const int64_t dt = now - s->last, cap = freq / 20;
        const int64_t half = s->interval / 2, win = s->interval <= 0 ? freq / 250 : half < cap ? half : cap;
        if (dt >= 0 && dt < win) return 0;
    } else if (s->src == src && now > s->last) {
        s->interval = now - s->last;
    }
    if (s->src != src) s->interval = 0;
    s->src = src;
    s->last = now;
    return 1;
}

// ---- frame rates ----
#define PR_CHAINS 4
// Present calls so far. shown: what the proxy shown_sc itself says it has put on the screen (GetLastPresentCount), generated frames too.
typedef struct { void* sc[PR_CHAINS]; int64_t n[PR_CHAINS]; int64_t game, fsr, proxy; void* shown_sc; uint32_t shown; } PrCounts;
typedef struct { int64_t start; PrCounts at; uint32_t ticks; int32_t active; int32_t had_ticks; } PrWindow;
#define PR_WINDOW_S 0.5

// r: game_thread, presenter, proxy, ticks, chains, presenter_recent set; hi / lo = busiest / quietest swapchain; was = the last
// window's active. Sets rendered, displayed, ratio, active. shown = frames/s by the proxy's own count (0 = not known): more of them
// than the proxy got from the game are generated ones, also where no hook sees them (XeSS-FG behind Streamline) or where both kinds
// look like one presenter (XeSS-FG). Else three ways to see the real rate, best first: the game thread's own
// presents next to the FidelityFX presenter's; the presents of the proxy swapchain (#154769); two chains, or the tick rate.
static inline void PrRatesPick(N3PrRates* r, double hi, double lo, double shown, int32_t was) {
    double real = r->chains >= 2 ? lo : hi;
    int32_t active = was;
    if (r->proxy >= 5.0 && shown > (was ? 1.08 : 1.15) * r->proxy) {
        r->rendered = r->proxy;
        r->displayed = shown;
        r->ratio = shown / r->proxy;
        r->active = 1;
        return;
    }
    r->displayed = hi;
    if (r->chains < 2 && r->ticks > 5 && (r->presenter_recent || hi > 1.4 * r->ticks)) real = r->ticks;
    r->ratio = real > 0.5 ? hi / real : 0.0;
    if (r->presenter >= 5.0 && r->game_thread >= 5.0) {
        real = r->game_thread;
        r->displayed = r->presenter;
        r->ratio = r->presenter / r->game_thread;
        active = r->ratio > (was ? 1.08 : 1.15);
    } else if (r->proxy >= 5.0 && r->presenter_recent && hi >= 5.0) {
        real = r->proxy;
        r->ratio = hi / r->proxy;
        active = r->ratio > (was ? 1.08 : 1.15);
    } else if (r->presenter_recent && real > 5 && r->ratio >= (was ? 1.08 : 1.15)) active = 1;
    else if (!was && real > 5 && r->ratio > 1.4) active = 1;
    else if (was && (r->ratio < 1.2 || real <= 5)) active = 0;
    if (real < 1.0 && r->proxy >= 1.0) {
        real = r->proxy;
        if (r->displayed < 1.0) r->displayed = r->proxy;
    }
    r->rendered = real;
    r->active = active;
}
// One game frame. 1 = a window ended and *r holds its rates (window is left alone), 0 = not yet.
static inline int32_t PrWindowStep(PrWindow* w, const PrCounts* c, int64_t now, int64_t freq, int32_t have_ticks, uint32_t ticks,
                                   int32_t presenter_recent, N3PrRates* r) {
    double hi = 0, lo = 0, shown = 0;
    const double el = PrSecs(now - w->start, freq);
    if (!w->start) {
        w->start = now;
        w->at = *c;
        w->ticks = ticks;
        w->had_ticks = have_ticks;
        return 0;
    }
    if (el < PR_WINDOW_S) return 0;
    r->ticks = have_ticks && w->had_ticks ? (double)(uint32_t)(ticks - w->ticks) / el : 0.0;
    r->chains = 0;
    for (int32_t i = 0; i < PR_CHAINS; ++i) {
        const double v = (double)(c->n[i] - w->at.n[i]) / el;
        if (!c->sc[i] || c->sc[i] != w->at.sc[i] || v < 1.0) continue;  // a slot reused inside the window is left out
        if (!r->chains || v > hi) hi = v;
        if (!r->chains || v < lo) lo = v;
        ++r->chains;
    }
    r->game_thread = (double)(c->game - w->at.game) / el;
    r->presenter = (double)(c->fsr - w->at.fsr) / el;
    r->proxy = (double)(c->proxy - w->at.proxy) / el;
    r->presenter_recent = presenter_recent;
    if (c->shown_sc && c->shown_sc == w->at.shown_sc && (int32_t)(c->shown - w->at.shown) > 0)  // less = its count began again
        shown = (double)(c->shown - w->at.shown) / el;
    PrRatesPick(r, hi, lo, shown, w->active);
    w->active = r->active;
    w->start = now;
    w->at = *c;
    w->ticks = ticks;
    w->had_ticks = have_ticks;
    return 1;
}
#endif
