// kb_grapple_calc.h - the style meter's "grapple on a Ki-broken boss" rule (human 2026-11-26, +GrapplePts), as Training's KiBreakTick applies
// it (training_ki_break.h): a finisher state starting while the boss is Ki-broken (now, last tick, or within 1.5 s of the last break / finisher
// window) at HP > 1 (not the HP-floor death blow). Pure; the Style Meter (stylemeter.c SmGrappleTick) feeds it per listed boss. Test: tests/kb_grapple_test.c.
#ifndef N3_KB_GRAPPLE_CALC_H
#define N3_KB_GRAPPLE_CALC_H
#include <stdint.h>
typedef struct { int broken, fin; uint32_t tLastWin; } KbGrState;
// One tick. broken: Ki broken now; fin: finisher state bits now (0 = none); hc: HP now; now: ms tick. Returns 1 = count one grapple.
static inline int KbGrappleStep(KbGrState* s, int broken, int fin, uint64_t hc, uint32_t now) {
    int g = 0;
    if (fin && !s->fin) {
        const int inBreak = broken || s->broken || (s->tLastWin && now - s->tLastWin < 1500);
        g = inBreak && hc > 1;
    }
    if (fin && !broken && s->broken) s->tLastWin = now;
    if (!fin && s->fin) s->tLastWin = now;
    if (!broken && s->broken) s->tLastWin = now;
    s->broken = broken; s->fin = fin;
    return g;
}
#endif
