// present_submit_calc.h - pure rule of the Present tool: what a client's submit() does to the ExecuteCommandLists call it is in
// (abi/present_abi.h "submit"; tests: tests/present_calc_test.c). Every list of the call reaches D3D12 once and in order.
#ifndef N3_PRESENT_SUBMIT_CALC_H
#define N3_PRESENT_SUBMIT_CALC_H
#include <stdint.h>

enum { PR_SUB_OWN = 0,    // none of the call's lists: the client's own work
       PR_SUB_TAKE = 1,   // the next lists of the call, in order: *pos moved on
       PR_SUB_BAD = 2 };  // a list twice, out of order or on another queue: must not reach D3D12

// want[0..n) = the call's lists, want[0..*pos) went out already. got[0..m) = what the client submits now.
static inline int32_t PrSubTake(void* const* want, uint32_t n, uint32_t* pos, int32_t same_queue, void* const* got, uint32_t m) {
    uint32_t p = *pos;
    if (!n && same_queue) return PR_SUB_TAKE;  // a call without lists: whatever the client submits stands for it
    for (uint32_t i = 0; i < m; ++i) {
        if (p < n && got[i] == want[p]) { ++p; continue; }
        for (uint32_t k = 0; k < n; ++k)
            if (got[i] == want[k]) return PR_SUB_BAD;
    }
    if (p == *pos) return PR_SUB_OWN;
    if (!same_queue) return PR_SUB_BAD;
    *pos = p;
    return PR_SUB_TAKE;
}
// 1 = the client's part is complete, 0 = the tool submits want[pos..n). taken: some submit() was a PR_SUB_TAKE (a call without lists).
static inline int32_t PrSubDone(uint32_t n, uint32_t pos, int32_t taken) { return n ? pos >= n : taken; }
#endif
