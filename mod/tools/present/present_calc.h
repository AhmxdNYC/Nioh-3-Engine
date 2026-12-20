// present_calc.h - pure rules of the Present tool (tests: tools/present/tests/present_calc_test.c).
// Filter table: add returns a handle (index + 1, never reused); the run order is lower order first, equal orders in add order.
#ifndef N3_PRESENT_CALC_H
#define N3_PRESENT_CALC_H
#include <stdint.h>

#define PR_FILTERS 8
typedef struct { int32_t n; int32_t order[PR_FILTERS]; } PrTable;

// Adds an entry with this order. Returns its handle (> 0) or 0 when the table is full.
static inline int32_t PrAdd(PrTable* t, int32_t order) {
    if (!t || t->n >= PR_FILTERS) return 0;
    t->order[t->n] = order;
    return ++t->n;
}
// Handles in run order into out[PR_FILTERS]. Returns the count.
static inline int32_t PrRunOrder(const PrTable* t, int32_t* out) {
    int32_t n = 0;
    if (!t) return 0;
    for (int32_t i = 0; i < t->n; ++i) {
        int32_t k = n;
        while (k > 0 && t->order[out[k - 1] - 1] > t->order[i]) { out[k] = out[k - 1]; --k; }  // stable: equal orders keep add order
        out[k] = i + 1;
        ++n;
    }
    return n;
}
#endif
