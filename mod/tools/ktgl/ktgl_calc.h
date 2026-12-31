// ktgl_calc.h - pure rule of the Ktgl tool (tests: tools/ktgl/tests/ktgl_calc_test.c): the token-table wrapper order.
// A wrapper may start while no LATER wrapper has started; it then becomes the latest. The same wrapper twice is fine.
#ifndef N3_KTGL_CALC_H
#define N3_KTGL_CALC_H
#include <stdint.h>

// cur = the latest wrapper that started. Returns 1 (go, *next = w) or 0 (refused, *next = cur).
static inline int KtglStep(int32_t cur, int32_t w, int32_t* next) {
    if (w <= 0 || cur > w) { if (next) *next = cur; return 0; }
    if (next) *next = w;
    return 1;
}
#endif
