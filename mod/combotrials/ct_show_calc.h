// ct_show_calc.h - "Show me": which of the game's inputs are down at which moment when a trial is performed (pure; tests/ct_show_test.cpp).
// A trial keeps the game's own input numbers and when each press was, so performing it is only laying them out in time again. Times: game time in ms from the first press.
#pragma once
#include <math.h>
#include "ct_play_calc.h"

#define CT_SHOW_HOLD 80      // a press whose length is not known
#define CT_SHOW_MIN 50       // shorter than this the game might not see it, at 30 frames
#define CT_SHOW_UP 40        // up this long before the same input goes down again
#define CT_SHOW_WITH 40      // what is held with a button goes down this long before it ..
#define CT_SHOW_KEEP 400     // .. and stays down when the next button wants it again this soon
#define CT_SHOW_STICK 50     // the stick is pushed this long before the button ..
#define CT_SHOW_STICK_MIN 110  // .. and at least this long after it went down
#define CT_SHOW_TAIL 1500    // the last move has this long to come and to be seen
#define CT_SHOW_MAX 180000   // longer than this nothing is performed
#define CT_SHOW_N (CT_STEPS * CT_IDS * 2)
typedef struct { int from, to; uint8_t id, press; } CtHeld;            // down from .. to (not included); press = the button itself, 0 = held with one
typedef struct { int from, to, step; uint8_t dir; } CtStick;
typedef struct { CtHeld h[CT_SHOW_N]; CtStick d[CT_STEPS]; int n, nd, end, presses; } CtPlan;

static inline CtHeld* CtShowLast(CtPlan* s, int id) { for (int i = s->n - 1; i >= 0; --i) if (s->h[i].id == id) return &s->h[i]; return 0; }
static inline void CtShowAdd(CtPlan* s, int id, int from, int to, int press) {
    if (CtWalks(id) || s->n >= CT_SHOW_N) return;  // walking comes from the stick
    CtHeld* l = CtShowLast(s, id);
    if (l && !press && from - l->to <= CT_SHOW_KEEP) { if (to > l->to) l->to = to; return; }
    if (l && l->to > from - CT_SHOW_UP) l->to = from - CT_SHOW_UP > l->from ? from - CT_SHOW_UP : l->from + 1;  // it must go up in between, or it is no press
    CtHeld h; h.from = from; h.to = to; h.id = (uint8_t)id; h.press = (uint8_t)press;
    s->h[s->n++] = h;
}
static inline int CtShowMake(CtPlan* s, const CtTrial* t) {  // 0 = nothing in it can be performed
    memset(s, 0, sizeof *s);
    int at = 0, first = 1;
    for (int i = 0; i < t->n; ++i) {
        const CtStep* k = &t->s[i];
        const CtPress* p = &k->press;
        if (!first) at += k->wait;
        first = 0;
        if (at > CT_SHOW_MAX) return 0;
        if (at + k->delay > s->end) s->end = at + k->delay;
        if (!p->nin) continue;  // it came by itself, and will again
        const int hold = !k->hold ? CT_SHOW_HOLD : k->hold < CT_SHOW_MIN ? CT_SHOW_MIN : k->hold;
        const int len = hold > 10000 ? 10000 : hold;
        for (int a = 0; a < p->nheld; ++a) CtShowAdd(s, p->held[a], at - CT_SHOW_WITH, at + len, 0);
        for (int a = 0; a < p->nin; ++a) CtShowAdd(s, p->in[a], at, at + len, 1);
        if (p->dir) { CtStick d; d.from = at - CT_SHOW_STICK; d.to = at + (len > CT_SHOW_STICK_MIN ? len : CT_SHOW_STICK_MIN); d.dir = (uint8_t)p->dir; d.step = i; if (s->nd && s->d[s->nd - 1].to > d.from) s->d[s->nd - 1].to = d.from; s->d[s->nd++] = d; }
        if (at + len > s->end) s->end = at + len;
        ++s->presses;
    }
    s->end += CT_SHOW_TAIL;
    return s->presses > 0;
}
static inline int CtShowStart(const CtPlan* s) { int a = 0; for (int i = 0; i < s->n; ++i) if (s->h[i].from < a) a = s->h[i].from; for (int i = 0; i < s->nd; ++i) if (s->d[i].from < a) a = s->d[i].from; return a; }  // <= 0
// What is down at t. A press between the last look and this one is not lost: it counts now, however short it was. Returns the stick (index in d + 1), 0 = in the middle.
static inline int CtShowAt(const CtPlan* s, double last, double t, uint64_t held[4]) {
    memset(held, 0, 32);
    if (t >= s->end) return 0;
    for (int i = 0; i < s->n; ++i) {
        const CtHeld* h = &s->h[i];
        if ((t >= h->from && t < h->to) || (h->press && h->from > last && h->from <= t)) held[h->id >> 6] |= 1ull << (h->id & 63);
    }
    for (int i = s->nd - 1; i >= 0; --i) if (t >= s->d[i].from && t < s->d[i].to) return i + 1;
    return 0;
}
// ---- the stick. The game turns the raw stick by the camera's angle: its angle = atan2(x, y) + camera (read in its code), whichever way y grows.
static inline double CtShowAngle(int dir, double front, int turn) {  // where the stick points in the world. turn as in CtDirOf; not known: its angles grow the other way round (a guess from the pad's y growing down)
    const double q = CT_PI / 2 * (turn > 0 ? 1 : -1);
    return CtWrap(front + (dir == CT_DIR_BACK ? CT_PI : dir == CT_DIR_RIGHT ? q : dir == CT_DIR_LEFT ? -q : 0));
}
static inline void CtShowRaw(double angle, double camera, uint32_t* x, uint32_t* y) {  // 0 .. 254, 127 = in the middle
    const double a = angle - camera;
    *x = (uint32_t)(int)(127.0 + 127.0 * sin(a) + 0.5); *y = (uint32_t)(int)(127.0 + 127.0 * cos(a) + 0.5);
}

// The trial's steps by the clock alone, for the ghost: how many are done at t (ms from the first press). ends = the end of the last press.
static inline int CtShowStepAt(const CtTrial* t, double ms) { int at = 0, n = 0; for (int i = 0; i < t->n; ++i) { if (i) at += t->s[i].wait; if (ms < at + t->s[i].delay) break; ++n; } return n; }

// ---- how it goes
enum { CSH_OFF, CSH_WAIT, CSH_SET, CSH_RUN, CSH_BACK, CSH_GHOST };  // WAIT = until he may begin, SET = in the stance, RUN = performs it, BACK = returns to the start; GHOST = the ghost does it
enum { CSE_NO, CSE_DONE, CSE_BUTTON, CSE_HIT, CSE_DEAD, CSE_LOAD, CSE_MENU, CSE_FOCUS, CSE_ONLINE, CSE_LEFT, CSE_MISSED, CSE_OTHER, CSE_STUCK, CSE_KEY, CSE_LATE, CSE_GHOST, CSE_N };  // why it is over
static const char* const k_ct_show_end[CSE_N] = {"", "performed to the end", "a button was pressed", "he was hit", "he died", "a load or a scene", "a menu is open", "another window is in front",
    "online, or it is not known", "the trial was left", "a move did not come out", "another character or weapon", "the game's frames do not come", "the key", "it took too long", "no ghost can be made now"};
enum { CSW_NO, CSW_PLACE, CSW_BUSY, CSW_BUTTON, CSW_MENU, CSW_WEAPON, CSW_STYLE, CSW_RIDES, CSW_N };  // why he cannot begin yet
static const char* const k_ct_show_wait[CSW_N] = {"", "stand on firm ground", "stand still for a moment", "let go of all buttons", "close the menu", "take the trial's weapon in your hand", "change to the trial's style first (Samurai or Ninja)", "get off first"};
#define CSH_CALM_MS 350.0    // all of it must be so for this long
#define CSH_WAIT_MS 6000.0
#define CSH_SET_MS 350.0     // after he took the stance
#define CSH_SEEN_MS 1100.0   // the finished trial stays this long before he goes back
#define CSH_FEED_MS 400      // no frame of the Frames tool for this long (real time): nothing is pressed any more
