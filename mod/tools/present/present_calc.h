// present_calc.h - pure rules of the Present tool (tests: tools/present/tests/present_calc_test.c). Part 1: the client tables, the
// loop breaker, the install wait and small limits. Part 2: present_submit_calc.h, part 3: present_frame_calc.h.
// Client table: add returns a handle (index + 1, never reused); the run order is lower order first, equal orders in add order.
#ifndef N3_PRESENT_CALC_H
#define N3_PRESENT_CALC_H
#include <stdint.h>

#define PR_FILTERS 8      // Present filters
#define PR_SUBMITS 8      // submit clients
#define PR_SLOTS 24       // frame clients and v2 observers together; the largest table
#define PR_CALL_MARK 15   // N3PrCallBuf.q[] slot the tool keeps: 1 = this call goes to the trace
typedef struct { int32_t n; int32_t order[PR_SLOTS]; } PrTable;
typedef struct { int32_t n; int32_t h[PR_SLOTS]; } PrRun;  // handles in run order; written once, then only read

// Adds an entry with this order. Returns its handle (> 0) or 0 when the table holds max entries.
static inline int32_t PrAddMax(PrTable* t, int32_t order, int32_t max) {
    if (!t || t->n >= max || t->n >= PR_SLOTS) return 0;
    t->order[t->n] = order;
    return ++t->n;
}
static inline int32_t PrAdd(PrTable* t, int32_t order) { return PrAddMax(t, order, PR_FILTERS); }
// Handles in run order into out[PR_SLOTS]. Returns the count.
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

// ---- hook loops (GitHub #38, #100, #138) ----
// Another overlay that hooks the same call before and after this hook makes it call itself through both until the stack is gone.
// No real chain nests 8 deep on one thread: that call goes straight to DXGI once. When DXGI's own function is patched in memory
// too, the direct call comes back as well: everything deeper is dropped.
#define PR_LOOP_DEPTH 8
static inline int32_t PrLoopStep(int32_t depth) {  // depth counts this call (1 = outermost). 0 go, 1 direct, 2 drop
    return depth < PR_LOOP_DEPTH ? 0 : depth == PR_LOOP_DEPTH ? 1 : 2;
}

// Length of the whole instructions at a function's start that are at least `need` bytes together and may run at another address
// (nothing relative to RIP), 0 = one of them is not known here.
static inline uint32_t PrMovableLen(const uint8_t* b, uint32_t cap, uint32_t need) {
    uint32_t n = 0;
    while (n < need) {
        const uint32_t left = cap - n, rex = left && (b[n] & 0xF0) == 0x40;
        const uint8_t* const p = b + n + rex;
        uint32_t len = 0;
        if (left < 8) return 0;
        if (p[0] == 0x90 || (p[0] >= 0x50 && p[0] <= 0x57)) len = 1;                                              // nop, push
        else if (p[0] == 0x89 || p[0] == 0x8B || p[0] == 0x8D || p[0] == 0x33 || p[0] == 0x2B) {                  // mov, lea, xor, sub
            const uint32_t mod = p[1] >> 6, rm = p[1] & 7;
            if (mod == 0 && rm == 5) return 0;                                                                    // [rip + x]
            if (mod != 3 && rm == 4 && (p[2] & 7) == 5 && !mod) return 0;
            len = 2 + (mod != 3 && rm == 4) + (mod == 1 ? 1 : mod == 2 ? 4 : 0);
        } else if (p[0] == 0x83 && p[1] >= 0xC0) len = 3;                                                         // sub / add r, imm8
        else if (p[0] == 0x81 && p[1] >= 0xC0) len = 6;                                                           // ... imm32
        if (!len) return 0;
        n += rex + len;
        if (n > cap) return 0;
    }
    return n;
}

// ---- when to install the hooks ----
// Known build: once the engine's frame counter has moved by 30, else after 300 s. Unknown build (the counter is not known): 10 s
// after d3d12.dll and dxgi.dll are both loaded, waiting at most 120 s for them.
enum { PR_INST_WAIT = 0, PR_INST_GO = 1, PR_INST_ANYWAY = 2 };  // ANYWAY: known build, but the counter never moved
typedef struct { int32_t have; uint32_t first; int32_t settling; uint32_t settle_at; } PrInstall;
static inline int32_t PrInstallStep(PrInstall* s, int32_t known, uint32_t ms, int32_t have_counter, uint32_t counter, int32_t modules,
                                    uint32_t* sleep_ms) {
    if (known) {
        *sleep_ms = 100;
        if (ms >= 300000) return PR_INST_ANYWAY;
        if (have_counter) {
            if (!s->have) { s->have = 1; s->first = counter; }
            else if (counter - s->first >= 30) return PR_INST_GO;
        }
        return PR_INST_WAIT;
    }
    if (!s->settling) {
        *sleep_ms = 250;
        if (ms < 120000 && !modules) return PR_INST_WAIT;
        s->settling = 1;
        s->settle_at = ms + 10000;
    }
    if (ms >= s->settle_at) return PR_INST_GO;
    *sleep_ms = s->settle_at - ms;
    return PR_INST_WAIT;
}

// ---- when to search the game's code (60-100 ms per pattern on 60 MB) ----
// id, encrypted: shared/code_settle.h. A search that missed is repeated when the code has changed since, else every 5 s.
#define PR_SEARCH_MS 5000
typedef struct { int32_t done; uint32_t id, at; } PrSearch;
static inline int32_t PrSearchDue(PrSearch* s, uint32_t id, int32_t encrypted, uint32_t ms) {
    if (ms - s->at < PR_SEARCH_MS && (encrypted || (s->done && id == s->id))) return 0;
    s->done = 1;
    s->id = id;
    s->at = ms;
    return 1;
}

// ---- who submits ----
// ra: a return address in the game's exe. 1 = the instruction before it is the game's own ExecuteCommandLists call, slot 10 of a
// vtable: call [reg+50h] (FF 50..57 50, with rsp FF 54 24 50) or the disp32 form (FF 90..97 50 00 00 00). A REX prefix changes nothing.
static inline int32_t PrIsEclCall(const uint8_t* ra) {
    if (ra[-3] == 0xFF && (ra[-2] & 0xF8) == 0x50 && ra[-2] != 0x54 && ra[-1] == 0x50) return 1;
    if (ra[-4] == 0xFF && ra[-3] == 0x54 && ra[-2] == 0x24 && ra[-1] == 0x50) return 1;
    return ra[-6] == 0xFF && (ra[-5] & 0xF8) == 0x90 && ra[-5] != 0x94 && ra[-4] == 0x50 && !ra[-3] && !ra[-2] && !ra[-1];
}

// ---- contexts rebuilt too fast ----
// Two presenters that fight over the site: 16 rebuilds within 30 s. (Not a cap over the session: the game stops and starts frame
// generation with every menu.)
#define PR_CHURN_N 16
#define PR_CHURN_S 30
typedef struct { int64_t at[PR_CHURN_N]; uint32_t n; } PrChurn;
static inline int32_t PrChurning(const PrChurn* c, int64_t now, int64_t freq) {
    return c->n >= PR_CHURN_N && now - c->at[c->n % PR_CHURN_N] < PR_CHURN_S * freq;
}
static inline void PrChurnNote(PrChurn* c, int64_t now) { c->at[c->n++ % PR_CHURN_N] = now; }

// ---- limits ----
#define PR_SUBMIT_SLOW_MS 4
#define PR_STAGE_SLOW_MS 8
#ifndef PR_DRAW_WAIT_MS
#define PR_DRAW_WAIT_MS 20     // the frame-generation presenter waits this long for a client that is busy on another thread
#endif
#define PR_LOST_WAIT_MS 1500   // CONTEXT_LOST: the client must let go of the context; INSTALLED: then the busy thread hands it over
// The 1st, 10th, 100th ... time is logged.
static inline int32_t PrLogNth(uint32_t n) {
    while (n >= 10 && n % 10 == 0) n /= 10;
    return n == 1;
}
// Present results that say the D3D12 device is gone (DEVICE_REMOVED, HUNG, RESET, DRIVER_INTERNAL_ERROR).
static inline int32_t PrIsRemoved(int32_t hr) {
    const uint32_t u = (uint32_t)hr;
    return u == 0x887A0005u || u == 0x887A0006u || u == 0x887A0007u || u == 0x887A0020u;
}
#endif
