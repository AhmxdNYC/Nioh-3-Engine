// present_submit.h - the Present tool's ExecuteCommandLists path (part of present.c; rules: present_submit_calc.h).
// Clients wrap each other: client 1 { submit() -> client 2 { submit() -> D3D12 } }. A PrLevel on the stack holds what one client was
// given and how much of it it submitted; the thread's innermost level is what submit() works on. While D3D12 itself runs there is
// no level: a hook in the driver's path that comes back here is a call of its own, and a fault in there is not a client's.
#pragma once

static PrTable g_subTab;
static PrRuns g_subRun;
static struct { PrClient c; N3PrSubmitFn fn; } g_s[PR_SUBMITS];
static volatile LONG g_badSubmits;

typedef struct { const PrRun* run; N3PrEclFn original; const void* caller; uint32_t flags; } PrCall;
typedef struct PrLevel {
    const PrCall* call;
    int32_t next;  // run index after this client
    void* queue;
    void* const* lists;
    uint32_t count, pos;
    int32_t taken;
    uint64_t below;  // cycles spent in submit()
} PrLevel;
typedef struct { PrLevel* level; int32_t in_d3d; } PrSubTls;
static __declspec(thread) PrSubTls t_sub;

static int32_t PrSubmitAdd(const N3PrSubmitClient* in, const char* owner) {
    int32_t h;
    if (!in || in->size < sizeof *in || !in->fn) return 0;
    AcquireSRWLockExclusive(&g_lock);
    h = PrAddMax(&g_subTab, in->order, PR_SUBMITS);
    if (h) {
        g_s[h - 1].fn = in->fn;
        ClientInit(&g_s[h - 1].c, "submit client", owner, in->off, in->ctx, in->gate, in->flags);
        Publish(&g_subRun, &g_subTab);
    }
    ReleaseSRWLockExclusive(&g_lock);
    LogAdded(h, "submit client", owner);
    return h;
}

static void SubD3d(PrSubTls* t, const PrCall* c, void* q, uint32_t n, void* const* lists) {
    PrLevel* const lv = t->level;
    t->level = NULL;
    ++t->in_d3d;
    __try { c->original(q, n, lists); }
    __finally {
        --t->in_d3d;
        t->level = lv;
    }
}
static int SubGuard(EXCEPTION_POINTERS* ep, PrFault* f, const PrSubTls* t, int32_t in_d3d) {
    if (t->in_d3d != in_d3d) return EXCEPTION_CONTINUE_SEARCH;  // D3D12 or the driver faulted below this client: a crash, as ever
    return Guard(ep, f);
}
static void SubRun(PrSubTls* t, const PrCall* c, int32_t i, void* q, uint32_t n, void* const* lists) {
    for (; i < c->run->n; ++i) {
        const int32_t k = c->run->h[i] - 1;
        const uint32_t cf = g_s[k].c.flags;
        if (!ClientOn(&g_s[k].c) || ((c->flags & N3PR_SF_NESTED) && !(cf & N3PR_CF_NESTED)) ||
            (!(c->flags & N3PR_SF_GAME) && (cf & N3PR_CF_GAME_ONLY)))
            continue;
        {
            N3PrSubmit s = {q, lists, n, c->flags, c->caller};
            PrLevel lv = {c, i + 1, q, lists, n, 0, 0, 0};
            PrLevel* const up = t->level;
            const int32_t in_d3d = t->in_d3d;
            PrFault ft = {0};
            const uint64_t t0 = __rdtsc();
            uint64_t dt;
            t->level = &lv;
            __try { g_s[k].fn(g_s[k].c.ctx, &s); }
            __except (SubGuard(GetExceptionInformation(), &ft, t, in_d3d)) { }
            t->level = up;
            dt = __rdtsc() - t0 - lv.below;
            SLOW_CHECK(&g_s[k].c, dt, PR_SUBMIT_SLOW_MS);
            if (ft.code) ClientFault(&g_s[k].c, &ft);
            if (PrSubDone(n, lv.pos, lv.taken)) return;
            lists += lv.pos;
            n -= lv.pos;
        }
    }
    SubD3d(t, c, q, n, lists);
}
// What a client submits at level lv. 0 = nothing of the call is in it (not handled here), 1 = done or dropped.
static int32_t SubTaken(PrSubTls* t, PrLevel* lv, void* q, uint32_t n, void* const* lists) {
    const int32_t what = PrSubTake(lv->lists, lv->count, &lv->pos, q == lv->queue, lists, n);
    if (what == PR_SUB_OWN) return 0;
    if (what == PR_SUB_BAD) {
        if (PrLogNth((uint32_t)InterlockedIncrement(&g_badSubmits)))
            Log(N3_LOG_ERROR, "PRESENT: submit() dropped: a list of the call twice, out of order or on another queue%s%s", "", "");
        return 1;
    }
    lv->taken = 1;
    SubRun(t, lv->call, lv->next, q, n, lists);
    return 1;
}
static void PrSubmit(void* q, uint32_t n, void* const* lists) {
    PrSubTls* const t = &t_sub;
    PrLevel* const lv = t->level;
    uint64_t t0;
    if (!q) return;
    if (!lv) {  // outside a callback: an ordinary call
        (*(N3PrEclFn**)q)[10](q, n, lists);
        return;
    }
    t0 = __rdtsc();
    if (!SubTaken(t, lv, q, n, lists)) SubD3d(t, lv->call, q, n, lists);
    lv->below += __rdtsc() - t0;
}
static void PrQueueSubmit(void* q, uint32_t n, void* const* lists, const void* caller, uint32_t flags, N3PrEclFn original) {
    PrSubTls* t;
    PrCall c;
    PrLevel* lv;
    c.run = g_subRun.now;
    if (!c.run) {
        original(q, n, lists);
        return;
    }
    c.original = original;
    c.caller = caller;
    c.flags = flags;
    t = &t_sub;
    lv = t->level;
    __try {
        if (lv) {  // a client called the queue itself
            const uint64_t t0 = __rdtsc();
            c.flags |= N3PR_SF_NESTED;
            if (!SubTaken(t, lv, q, n, lists)) SubRun(t, &c, 0, q, n, lists);
            lv->below += __rdtsc() - t0;
        } else {
            SubRun(t, &c, 0, q, n, lists);
        }
    } __finally {
        t->level = lv;  // also when a driver fault unwinds past here into somebody else's handler
    }
}
