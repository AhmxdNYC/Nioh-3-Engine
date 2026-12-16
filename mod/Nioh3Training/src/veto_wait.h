// veto_wait.h - GroupAI veto wait tracking + the "vetoed too long" rule (user 2026-12-15). Pure (no game access): tests/veto_wait_test.c.
// An enemy that wants to attack is asked again every AI tick, so a run of vetoes for one enemy is its WAIT. Stats: how long enemies wait from the first veto to the
// moment they are allowed (histogram, mean, max). Rule: an enemy whose STAGGER vetoes have run for maxWaitMs or more is let through (stagger only, never the cap), so
// nobody is starved by turn order. Aggression only goes up.
#ifndef VETO_WAIT_H
#define VETO_WAIT_H
#include <stdint.h>
#include <string.h>
enum { VW_N = 48 };
typedef struct { uint64_t chr, first, last; } VwSlot;
typedef struct { VwSlot s[VW_N]; long cnt, sum, max, b[5], bypass; } VwState;
static void VwRecord(VwState* v, uint64_t wait) {
    ++v->cnt; v->sum += (long)wait; if ((long)wait > v->max) v->max = (long)wait;
    ++v->b[wait < 300 ? 0 : wait < 600 ? 1 : wait < 1000 ? 2 : wait < 2000 ? 3 : 4];
}
static VwSlot* VwFind(VwState* v, uint64_t chr, int claim, uint64_t now) {
    int free_i = -1, old_i = 0;
    for (int i = 0; i < VW_N; ++i) {
        if (v->s[i].chr == chr) return &v->s[i];
        if (!v->s[i].chr && free_i < 0) free_i = i;
        if (v->s[i].last < v->s[old_i].last) old_i = i;
    }
    if (!claim) return 0;
    VwSlot* p = &v->s[free_i >= 0 ? free_i : old_i]; p->chr = chr; p->first = p->last = now; return p;
}
// one veto for this enemy at time now. isStagger = the veto is the stagger one (the only one the rule may lift). Returns 1 = let it through (rule fired).
static int VwVeto(VwState* v, uint64_t chr, uint64_t now, int staleMs, int maxWaitMs, int isStagger) {
    VwSlot* p = VwFind(v, chr, 1, now);
    if (now - p->last > (uint64_t)staleMs) p->first = now;   // the previous run ended unseen (the enemy gave up): a new wait starts
    p->last = now;
    if (isStagger && maxWaitMs > 0 && now - p->first >= (uint64_t)maxWaitMs) { VwRecord(v, now - p->first); ++v->bypass; p->chr = 0; return 1; }
    return 0;
}
// this enemy was allowed (no veto): close its wait if it had one running
static void VwAllow(VwState* v, uint64_t chr, uint64_t now, int staleMs) {
    VwSlot* p = VwFind(v, chr, 0, now); if (!p) return;
    if (now - p->last <= (uint64_t)staleMs) VwRecord(v, now - p->first);
    p->chr = 0;
}
#endif
