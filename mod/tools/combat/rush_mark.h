// rush_mark.h - Boss Rush: the two marks on the boss Ki bar over the colour of the speed event (pure, no game access; tests/rush_mark_test.c).
// Green = the gap: his blow is over and he stands or recovers. The visible fill is green at once and runs out from its end towards its start, empty when he may attack again.
// Purple = he left an attack early: the same look, empty when the first blow of his next attack lands.
// It only watches: nothing here changes the fight. Glue: combat_rush.h RushEvent, look: ki_creep_calc.h, painter's side: combat_kistate.h.
#ifndef N3_RUSH_MARK_H
#define N3_RUSH_MARK_H
#include "rush_event.h"
enum { N3MK_NONE = 0, N3MK_GAP, N3MK_CANCEL };
#define N3MK_CANCEL_MS 600.0    /* the first blow of the next attack is not known */
#define N3MK_SAY_MS 6000        /* no blow for so long: the log line is written without one */
typedef struct N3MarkNote { int on, planned, shown, over, next, blow; uint64_t from; } N3MarkNote;  // one mark for the log: over = the bar let go of it; next / blow = ms until his next attack / its first blow, -1 = not yet
typedef struct N3RushMark {
    int kind; double left, a; uint64_t t0, t1, last, row, gap;              // left runs straight from a at t0 to 0 at t1; the attack looked at; the gap shown last
    int mid, swung; N3MarkNote note[3], said; int begins, over;                   // this attack's first blow is through; this tick: the kind that began, the kind whose line is ready (in `said`)
} N3RushMark;
static inline void N3MarkSay(N3RushMark* m, int k) { if (m->note[k].on) { m->said = m->note[k]; m->over = k; m->note[k].on = 0; } }
static inline void N3MarkEnd(N3RushMark* m, uint64_t now) {
    if (m->kind) { N3MarkNote* const n = &m->note[m->kind]; n->over = 1; n->shown = (int)(now - n->from); }
    m->kind = N3MK_NONE; m->left = 0;
}
static inline void N3MarkBegin(N3RushMark* m, int k, uint64_t now, double ms) {
    N3MarkEnd(m, now); N3MarkSay(m, k); if (ms < 1) ms = 1;
    m->kind = k; m->left = m->a = 1; m->t0 = now; m->t1 = now + (uint64_t)(ms + 0.5); m->begins = k;
    const N3MarkNote n = {1, (int)(ms + 0.5), 0, 0, -1, -1, now}; m->note[k] = n;
}
// The end is known better now: it goes on from where it is, never back up.
static inline void N3MarkAim(N3RushMark* m, uint64_t now, double ms) {
    const double t1 = (double)now + (ms < 1 ? 1 : ms), d = t1 - (double)m->t1; if (d < 30 && d > -30) return;
    m->a = m->left; m->t0 = now; m->t1 = (uint64_t)(t1 + 0.5);
}
// How long until he may begin again by himself: the rest of the pause, or of his recovery if that is longer. The cancel lock and the slow event play the recovery out.
static inline double N3MarkGapMs(const N3RushCfg* c, const N3RushBeat* b, const N3RushEvent* e, const N3BeatAct* a, uint64_t now) {
    const double pause = e->gapTill > now ? (double)(e->gapTill - now) : 0; double stop = b->rec;
    if (e->mid || !b->attacking || b->rec <= 0) return pause;
    if (!a->locked && e->kind != N3EV_SLOW && c->recoveryPct < 100) { stop = b->rec * c->recoveryPct / 100.0; if (stop < b->end) stop = b->end; }
    const double r = b->pct > 0 ? (stop - b->frames) / (b->pct * 0.0006) : 0; return r > pause ? r : pause;
}
// Each tick, after N3EvStep. cancel = the action before was an attack he left early by his own choice (not by his string, not broken by the player).
static inline void N3MarkStep(N3RushMark* m, const N3RushCfg* c, N3RushBeat* b, const N3RushEvent* e, const N3BeatAct* a, int cancel, uint64_t now) {
    m->begins = m->over = 0; const int fresh = a->row != m->row || b->changed, out = a->down || a->broke || e->broke || !a->ok || !N3BeatOn(c); m->row = a->row;
    if (fresh) m->swung = 0;
    // his next attack and its first blow, for the log
    const int blow = b->attacking && b->hit > 0 && !m->swung && b->frames >= b->hit; if (blow) m->swung = 1;
    for (int k = 1; k < 3; ++k) { N3MarkNote* const n = &m->note[k]; if (!n->on) continue;
        if (b->changed && n->next < 0 && (n->from < now || k == N3MK_CANCEL)) n->next = (int)(now - n->from);
        if (blow && n->next >= 0) n->blow = (int)(now - n->from); }
    if (out) N3MarkEnd(m, now);                                             // the game's own states come first
    else {
        const int recovers = b->attacking && !e->mid && (a->past > 0 || (!a->past && b->end > 0 && b->frames >= b->end));
        if (m->kind == N3MK_GAP && (b->changed || (m->mid ? !e->mid || now >= e->midTill : b->attacking && !recovers))) N3MarkEnd(m, now);
        if (m->kind == N3MK_CANCEL && (blow || recovers || a->react)) N3MarkEnd(m, now);
        if (e->gapTill && e->gapTill != m->gap && now < e->gapTill) { m->gap = e->gapTill; m->mid = e->mid; N3MarkBegin(m, N3MK_GAP, now, N3MarkGapMs(c, b, e, a, now)); }
        else if (cancel && !a->react && m->kind != N3MK_GAP) N3MarkBegin(m, N3MK_CANCEL, now, b->attacking && b->hit > 0 ? (b->hit - b->frames) / (b->pct * 0.0006) : N3MK_CANCEL_MS);
        else if (m->kind == N3MK_GAP && b->attacking && e->gapTill) N3MarkAim(m, now, N3MarkGapMs(c, b, e, a, now));
        else if (m->kind == N3MK_CANCEL && b->attacking && b->hit > 0) N3MarkAim(m, now, (b->hit - b->frames) / (b->pct * 0.0006));
        if (m->kind) { if (now >= m->t1) N3MarkEnd(m, now); else { const double l = m->a * (double)(m->t1 - now) / (double)(m->t1 - m->t0); if (l < m->left) m->left = l; } }
    }
    for (int k = 1; k < 3 && !m->over; ++k) { const N3MarkNote* n = &m->note[k]; if (n->on && n->over && (n->blow >= 0 || out || now - n->from > N3MK_SAY_MS)) N3MarkSay(m, k); }
    b->mark = m->kind; b->markLeft = (float)m->left; b->markRate = m->kind ? (float)(m->a / (double)(m->t1 - m->t0)) : 0;
}
#endif
