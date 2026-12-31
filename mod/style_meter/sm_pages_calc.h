// sm_pages_calc.h - text rules of the Style Meter's "Best scores" pages (style_meter/sm_pages.h, a Page Provider drawn in the Style
// Meter's own tab). Same texts as the 2.0.27 Boss Rematch page and EngineFix's 2.0.28 modextras_calc.h they replace. Pure C.
// Tests: Nioh3Training/tests/sm_pages_test.c.
#ifndef N3_SM_PAGES_CALC_H
#define N3_SM_PAGES_CALC_H
#include <stdio.h>
#include <stddef.h>

// One boss row: "<name>   best <grade>   <k> scores"; best = the first 8 characters of that boss's first score line
static inline void SmpScoreBossText(const char* name, const char* bestLine, int k, char* out, size_t n) {
    char best[9];
    snprintf(best, sizeof best, "%s", bestLine ? bestLine : "");
    snprintf(out, n, "%.40s   best %s   %d score%s", name && name[0] ? name : "?", best, k, k == 1 ? "" : "s");
}
// The boss pages show at most this many bosses / scores per boss (the score table keeps 3 per boss)
#define SMP_BOSS_MAX 120
#define SMP_SCORES 3

#endif
