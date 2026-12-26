// ct_cheer_calc.h - the words that cheer a player on while a trial goes well (pure; tests/ct_play_test.cpp, widths: tests/ct_draw_test.cpp).
// Three lists: a step done right, the same later in the trial or after clears in a row, and the whole trial done. Each list is shuffled and used up before
// a word comes again. Plain words of our own; keep them short, they stand where "Too early" stands.
#pragma once
#include "ct_play_calc.h"

static const char* const k_ct_good[] = {
    "Good", "Nice", "Right", "Yes", "Got it", "Nice one", "Good one", "Well timed", "Good timing", "Nice timing", "On time", "Right on time", "Clean", "Neat", "Smooth", "Sharp", "Solid", "Steady",
    "Spot on", "That is it", "Like that", "Just like that", "Keep going", "Keep it up", "Going well", "Looking good", "Good hit", "Nice hit", "Good rhythm", "Nice rhythm", "Good eye", "Good hands",
    "You have it", "Right on", "All good", "Crisp", "Nice flow", "Good flow", "Stay with it", "Well placed"};
static const char* const k_ct_great[] = {
    "Great", "Great hit", "Great timing", "Very good", "Very nice", "So smooth", "So clean", "Super", "Superb", "Brilliant", "Lovely", "Beautiful", "Wonderful", "Strong", "Strong work", "On fire",
    "Full speed", "What a flow", "Great hands", "Great focus", "Fantastic", "Amazing", "Terrific", "Top form", "In the zone", "Quick hands", "Like a pro", "Like a master", "Keep the flow",
    "What timing", "Really strong", "Rock solid", "You are flying", "Pure rhythm", "Razor sharp"};
static const char* const k_ct_finish[] = {
    "Well done", "Trial done", "All the way", "No mistakes", "You did it", "You made it", "Splendid", "Flawless", "Great run", "Perfect run", "Clean run", "Beautiful run",
    "Full marks", "First class", "Masterful", "What a finish", "Great finish", "Strong finish", "Start to finish", "Bravo", "Hats off", "Take a bow", "Well earned", "Mastered", "Nailed it",
    "Simply great", "Brilliant run", "What a run"};
#define CT_CHEER_MAX 64
#define CT_CHEER_MS 900.0  // then the word goes away; the next right step replaces it sooner. After the whole trial it stays as long as the finished list
enum { CTC_GOOD, CTC_GREAT, CTC_FINISH, CTC_N };
static const struct { const char* const* w; int n; } k_ct_cheer[CTC_N] = {
    {k_ct_good, (int)(sizeof k_ct_good / sizeof *k_ct_good)}, {k_ct_great, (int)(sizeof k_ct_great / sizeof *k_ct_great)}, {k_ct_finish, (int)(sizeof k_ct_finish / sizeof *k_ct_finish)}};

typedef struct { uint32_t rnd; uint8_t bag[CTC_N][CT_CHEER_MAX]; int left[CTC_N], last[CTC_N]; const char* now; int kind; double until; } CtCheer;  // now null = nothing is said
static inline void CtCheerInit(CtCheer* c, uint32_t seed) { memset(c, 0, sizeof *c); c->rnd = seed | 1; for (int i = 0; i < CTC_N; ++i) c->last[i] = -1; }
static inline int CtCheerRnd(CtCheer* c, int n) { c->rnd ^= c->rnd << 13; c->rnd ^= c->rnd >> 17; c->rnd ^= c->rnd << 5; return (int)((c->rnd >> 8) % (uint32_t)n); }
static inline const char* CtCheerPick(CtCheer* c, int kind) {
    const int n = k_ct_cheer[kind].n;
    if (!c->left[kind]) {  // all were used: shuffle anew, and the last one does not come first
        for (int i = 0; i < n; ++i) c->bag[kind][i] = (uint8_t)i;
        for (int i = n - 1; i > 0; --i) { const int j = CtCheerRnd(c, i + 1); const uint8_t t = c->bag[kind][i]; c->bag[kind][i] = c->bag[kind][j]; c->bag[kind][j] = t; }
        if (c->bag[kind][n - 1] == c->last[kind]) { const uint8_t t = c->bag[kind][0]; c->bag[kind][0] = c->bag[kind][n - 1]; c->bag[kind][n - 1] = t; }
        c->left[kind] = n;
    }
    c->last[kind] = c->bag[kind][--c->left[kind]];
    return k_ct_cheer[kind].w[c->last[kind]];
}
// A step was right just now (p is already past it).
static inline void CtCheerStep(CtCheer* c, const CtPlay* p, double now) {
    if (p->told) { c->now = 0; return; }  // the last mistake is still being said
    c->kind = p->phase == CTP_DONE ? CTC_FINISH : p->step * 2 > p->t->n || p->row >= 2 ? CTC_GREAT : CTC_GOOD;
    c->now = CtCheerPick(c, c->kind);
    c->until = now + (p->phase == CTP_DONE ? CT_DONE_MS : CT_CHEER_MS);
}
// Every frame, after CtPlayTime. 1 = the word goes away now: its time is over, or something went wrong.
static inline int CtCheerTime(CtCheer* c, const CtPlay* p, double now) {
    if (!c->now || (now <= c->until && p->phase != CTP_FAIL)) return 0;
    c->now = 0;
    return 1;
}
