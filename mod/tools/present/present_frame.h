// present_frame.h - the Present tool's frame side (part of present.c; rules: present_frame_calc.h): stages, v2 observers, counting,
// presenter threads, rates, state.
#pragma once

// frame clients and v2 observers share one table and so one order
static PrTable g_frTab;
static PrRuns g_frRun;
static struct {
    PrClient c;
    N3PrFrameFn fn;      // v3 client
    N3PrObserverFn obs;  // v2 observer
    uint32_t stages;
    volatile LONG busy;  // thread id that is in fn
    volatile LONG told;  // INSTALLED: TOLD_*
    uint64_t known[2];   // ids of the game's and the presenter's context it worked with last, 0 = none
} g_fr[PR_SLOTS];
static volatile LONG g_hook, g_delivers, g_busySkips, g_presenters, g_loopDirect, g_loopDrop;
static volatile LONG g_tid;
static volatile LONG64 g_lastPresent;

// ---- presenting threads and counts ----
static struct { void* volatile sc; volatile LONG64 n, last; } g_chain[PR_CHAINS];
static volatile LONG64 g_nGame, g_nFsr, g_nProxy, g_lastFsr;
static struct { void* volatile sc; volatile LONG n; } g_shown;  // the game's proxy and its own count of shown frames
typedef struct { int32_t known; uint32_t role; PrFeed feed; int32_t loop[2]; } PrThread;
static __declspec(thread) PrThread t_thr;

static void PrNoteTid(uint32_t tid) { if ((uint32_t)g_tid != tid) InterlockedExchange(&g_tid, (LONG)tid); }
static uint32_t PrTid(void) { return (uint32_t)g_tid; }
static int64_t PrLastPresent(void) { return g_lastPresent; }
static void PrNotePresent(int64_t qpc) { InterlockedExchange64(&g_lastPresent, qpc); }
static void PrSiteDelivers(uint32_t stages) { InterlockedExchange(&g_delivers, (LONG)stages); }
static uint32_t PrDelivered(void) { return (uint32_t)g_delivers; }

static void PrNoteShown(void* sc, uint32_t n) {
    g_shown.n = (LONG)n;
    g_shown.sc = sc;
}
static void CountChain(void* sc, int64_t now) {
    for (int32_t i = 0; i < PR_CHAINS; ++i)
        if (g_chain[i].sc == sc) {
            InterlockedIncrement64(&g_chain[i].n);
            g_chain[i].last = now;
            return;
        }
    for (int32_t i = 0; i < PR_CHAINS; ++i) {  // a free slot, or one whose swapchain has been quiet for 2 s
        void* cur = g_chain[i].sc;
        if (cur && PrSecs(now - g_chain[i].last, g_freq) <= 2.0) continue;
        if (InterlockedCompareExchangePointer(&g_chain[i].sc, sc, cur) == cur) {
            g_chain[i].n = 1;
            g_chain[i].last = now;
            return;
        }
    }
}
static PrRange ImageRange(HMODULE m) {
    PrRange r = {0, 0};
    if (m) {
        const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)((const uint8_t*)m + ((const IMAGE_DOS_HEADER*)m)->e_lfanew);
        r.lo = (uintptr_t)m;
        r.hi = r.lo + nt->OptionalHeader.SizeOfImage;
    }
    return r;
}
static int32_t ThreadIsFsr(void) {  // FidelityFX names its presenter "AMD FSR Presenter Thread"
    typedef HRESULT(WINAPI * GetDescFn)(HANDLE, PWSTR*);
    const HMODULE k = GetModuleHandleW(L"kernelbase.dll");
    const GetDescFn get = k ? (GetDescFn)(void*)GetProcAddress(k, "GetThreadDescription") : NULL;
    PWSTR w = NULL;
    int32_t is = 0;
    if (get && SUCCEEDED(get(GetCurrentThread(), &w)) && w) {
        is = wcsstr(w, L"FSR") || wcsstr(w, L"FrameInterpolation");
        LocalFree(w);
    }
    return is;
}
static int32_t ThreadRole(void) {  // the whole stack, once per presenting thread
    uintptr_t frames[248];
    PrRange start[2];
    int32_t n = 0, role = PR_ROLE_UNKNOWN;
    __try {
        start[0] = ImageRange(GetModuleHandleW(L"ntdll.dll"));
        start[1] = ImageRange(GetModuleHandleW(L"kernel32.dll"));
        while (n + 62 <= 248) {
            const USHORT got = RtlCaptureStackBackTrace((DWORD)n, 62, (PVOID*)(frames + n), NULL);
            n += got;
            if (got < 62) break;
        }
        if (n < 248) role = PrRole(frames, n, ImageRange(GetModuleHandleW(NULL)), start, 2);
    } __except (EXCEPTION_EXECUTE_HANDLER) { role = PR_ROLE_UNKNOWN; }
    return role;
}
static void PrEvent(int32_t event, int64_t a, int64_t b);
static uint32_t PrNoteCall(void* sc, int64_t now, uint32_t src) {
    PrThread* const t = &t_thr;
    if (src == N3PR_SRC_PROXY || src == N3PR_SRC_PROXY_AGAIN) {
        // the proxy's own call is the game's real frame: with frame generation the game's thread presents nothing itself (#228, #292)
        InterlockedIncrement64(&g_nProxy);
        PrNotePresent(now);
        if (src == N3PR_SRC_PROXY && !(t->role & N3PR_FF_FSR)) {
            PrEvent(N3PR_EV_GAME_PRESENT, now, 0);
            if (PrFeedTake(&t->feed, 2, now, g_freq)) PrEvent(N3PR_EV_GAME_FRAME, now, 0);
        }
        return t->role;
    }
    PrNotePresent(now);
    CountChain(sc, now);
    if (!t->known) {
        t->known = 1;
        t->role = ThreadIsFsr() ? N3PR_FF_FSR : ThreadRole() == PR_ROLE_FOREIGN ? N3PR_FF_FOREIGN : 0;
        if (t->role) InterlockedOr(&g_presenters, (LONG)t->role);
    }
    if (t->role & N3PR_FF_FSR) {
        g_lastFsr = now;
        InterlockedIncrement64(&g_nFsr);
        return t->role;
    }
    PrNoteTid(GetCurrentThreadId());
    InterlockedIncrement64(&g_nGame);
    if (src == N3PR_SRC_BOTTOM) {
        if (PrFeedTake(&t->feed, 1, now, g_freq)) PrEvent(N3PR_EV_GAME_FRAME, now, 0);
        PrEvent(N3PR_EV_GAME_PRESENT, now, 0);
    }
    return t->role;
}
static int64_t PrFrames(void) {
    int64_t n = g_nGame;
    if (n) return n;
    for (int32_t i = 0; i < PR_CHAINS; ++i) n += g_chain[i].n;
    return n ? n : g_nProxy;
}
static int32_t PrLoopEnter(int32_t kind) {
    const int32_t s = PrLoopStep(++t_thr.loop[kind & 1]);
    if (s) InterlockedIncrement(s == N3PR_LOOP_DIRECT ? &g_loopDirect : &g_loopDrop);
    return s;
}
static void PrLoopLeave(int32_t kind) { --t_thr.loop[kind & 1]; }

// ---- rates: one writer at a time, readers copy ----
static N3PrRates g_rates;
static volatile LONG g_ratesSeq, g_winBusy;
static PrWindow g_win;
static uint64_t g_winContext;
static uint32_t g_windows;
static int32_t RatesCopy(N3PrRates* out) {
    for (int32_t i = 0; i < 1000; ++i) {
        const LONG s = g_ratesSeq;
        *out = g_rates;
        MemoryBarrier();
        if (!(s & 1) && s == g_ratesSeq) return 1;
        YieldProcessor();
    }
    memset(out, 0, sizeof *out);
    return 0;
}
static void RatesPut(const N3PrRates* r) {
    InterlockedIncrement(&g_ratesSeq);
    g_rates = *r;
    InterlockedIncrement(&g_ratesSeq);
}
static int32_t RatesTick(const N3PrFrame* f) {  // 1 = a window ended
    N3PrRates r = {0};
    PrCounts c;
    int32_t ended;
    if (InterlockedExchange(&g_winBusy, 1)) return 0;
    if (g_winContext != f->context) {  // another swapchain: measure from here
        g_winContext = f->context;
        memset(&g_win, 0, sizeof g_win);
        RatesPut(&r);
    }
    if (!g_win.start || PrSecs(f->qpc - g_win.start, g_freq) >= PR_WINDOW_S) {
        for (int32_t i = 0; i < PR_CHAINS; ++i) {
            c.sc[i] = g_chain[i].sc;
            c.n[i] = g_chain[i].n;
        }
        c.game = g_nGame;
        c.fsr = g_nFsr;
        c.proxy = g_nProxy;
        c.shown_sc = g_shown.sc;
        c.shown = (uint32_t)g_shown.n;
        ended = PrWindowStep(&g_win, &c, f->qpc, g_freq, (f->flags & N3PR_FF_TICKS) != 0, f->ticks,
                             g_lastFsr && PrSecs(f->qpc - g_lastFsr, g_freq) < 1.0, &r);
        if (ended) {
            r.window = ++g_windows;
            RatesPut(&r);
        }
    } else {
        ended = 0;
    }
    InterlockedExchange(&g_winBusy, 0);
    return ended;
}
static int32_t PrGetRates(N3PrRates* out, uint32_t size) {
    N3PrRates r;
    if (!out) return 0;
    RatesCopy(&r);
    memcpy(out, &r, size < sizeof r ? size : sizeof r);
    return r.window != 0;
}

// ---- stages ----
// What a client hears once is kept as a state, not sent as an event: a client that is busy, or gated off, at that moment gets it before
// or after its next stage. told: INSTALLED. known: the contexts it has worked with.
enum { TOLD_NO, TOLD_YES, TOLD_OWED, TOLD_NOW };  // NOW: TellInstalled is at it
static int32_t FrameEnter(int32_t k, uint32_t ms) {  // 1 = this thread has the client; 0 = it is busy
    const LONG me = (LONG)GetCurrentThreadId();
    LONG held = InterlockedCompareExchange(&g_fr[k].busy, me, 0);
    if (!held) return 1;
    if (held != me) {
        LARGE_INTEGER t0, t;
        QueryPerformanceCounter(&t0);
        for (t = t0; ms && t.QuadPart - t0.QuadPart < g_freq * (int64_t)ms / 1000; QueryPerformanceCounter(&t)) {
            if (!InterlockedCompareExchange(&g_fr[k].busy, me, 0)) return 1;
            if (!SwitchToThread()) YieldProcessor();
        }
    }
    InterlockedIncrement(&g_busySkips);
    return 0;
}
static int32_t FrameRun(int32_t k, const N3PrFrame* f) {  // the client is entered
    PrFault ft = {0};
    int32_t r = 0;
    uint64_t t0;
    if (g_fr[k].c.off) return 0;  // it faulted, maybe on the other thread while this one waited
    t0 = __rdtsc();
    __try { r = g_fr[k].fn(g_fr[k].c.ctx, f); }
    __except (Guard(GetExceptionInformation(), &ft)) { r = 0; }
    t0 = __rdtsc() - t0;
    if (ft.code) ClientFault(&g_fr[k].c, &ft);  // still marked busy: off() never meets the client's own stage
    if (!(f->stage & (N3PR_ST_INSTALLED | N3PR_ST_CONTEXT | N3PR_ST_CONTEXT_LOST))) SLOW_CHECK(&g_fr[k].c, t0, PR_STAGE_SLOW_MS);
    return r != 0;
}
static void FrameOwed(int32_t k) {
    static const N3PrRates none = {0};
    N3PrFrame f = {0};
    if (g_fr[k].told != TOLD_OWED || !ClientOn(&g_fr[k].c)) return;
    InterlockedExchange(&g_fr[k].told, TOLD_YES);
    f.size = (uint32_t)sizeof f;
    f.stage = N3PR_ST_INSTALLED;
    f.result = g_hook > 0;
    f.rates = &none;
    FrameRun(k, &f);
}
static void FrameLeave(int32_t k) {
    do {
        FrameOwed(k);
        InterlockedExchange(&g_fr[k].busy, 0);
        // owed since: whoever owes it tries to enter after saying so, and this thread looks after leaving, so one of the two sees it
    } while (g_fr[k].told == TOLD_OWED && ClientOn(&g_fr[k].c) &&
             !InterlockedCompareExchange(&g_fr[k].busy, (LONG)GetCurrentThreadId(), 0));
}
#define PR_ST_IN_CONTEXT (N3PR_ST_CONTEXT | N3PR_ST_FRAME | N3PR_ST_RATES | N3PR_ST_TICK | N3PR_ST_BEFORE_DRAW | N3PR_ST_DRAW)
static uint64_t* KnownContext(int32_t k, const N3PrFrame* f) { return &g_fr[k].known[(f->flags & N3PR_FF_FG_CONTEXT) != 0]; }
static void FrameContext(int32_t k, const N3PrFrame* f) {  // the client is entered: CONTEXT_LOST and CONTEXT that it has missed
    uint64_t* const known = KnownContext(k, f);
    N3PrFrame c;
    if (f->stage == N3PR_ST_CONTEXT_LOST) *known = 0;
    if (!(f->stage & PR_ST_IN_CONTEXT) || !f->context || *known == f->context) return;
    c = *f;
    c.flags &= N3PR_FF_FG_CONTEXT | N3PR_FF_QUEUE_CAPTURED;
    c.call = 0;
    c.ticks = c.buffer_index = c.width = c.height = c.format = 0;
    c.proxy_queue = c.back_buffer = NULL;
    if (*known && (g_fr[k].stages & N3PR_ST_CONTEXT_LOST)) {
        N3PrFrame l = c;
        l.stage = N3PR_ST_CONTEXT_LOST;
        l.context = *known;
        l.swapchain = l.device = l.queue = NULL;  // gone already
        FrameRun(k, &l);
    }
    *known = f->context;
    if (f->stage == N3PR_ST_CONTEXT || !(g_fr[k].stages & N3PR_ST_CONTEXT)) return;
    c.stage = N3PR_ST_CONTEXT;
    FrameRun(k, &c);
}
static int32_t FrameCall(int32_t k, const N3PrFrame* f, int32_t catch_up) {  // catch_up: only what it has missed
    const uint32_t ms = f->stage == N3PR_ST_CONTEXT_LOST ? PR_LOST_WAIT_MS
                        : f->stage == N3PR_ST_DRAW && (f->flags & N3PR_FF_FG_CONTEXT) && !catch_up ? PR_DRAW_WAIT_MS : 0;
    int32_t r = 0;
    if (!ClientOn(&g_fr[k].c) || !FrameEnter(k, ms)) return 0;
    FrameOwed(k);
    FrameContext(k, f);
    if (!catch_up) r = FrameRun(k, f);
    FrameLeave(k);
    return r;
}
static int32_t FrameMissed(int32_t k, const N3PrFrame* f) {  // for a client that is not called in every frame
    return (f->stage & (N3PR_ST_FRAME | N3PR_ST_DRAW)) &&
           (g_fr[k].told == TOLD_OWED || ((g_fr[k].stages & N3PR_ST_CONTEXT) && f->context && *KnownContext(k, f) != f->context));
}
static void ObserverCall(int32_t k, int32_t event, int64_t a, int64_t b) {
    PrFault ft = {0};
    if (!ClientOn(&g_fr[k].c)) return;
    __try { g_fr[k].obs(g_fr[k].c.ctx, event, a, b); }
    __except (Guard(GetExceptionInformation(), &ft)) { }
    if (ft.code) ClientFault(&g_fr[k].c, &ft);
}
static void PrEvent(int32_t event, int64_t a, int64_t b) {
    const PrRun* run = g_frRun.now;
    if (!run) return;
    for (int32_t i = 0; i < run->n; ++i)
        if (g_fr[run->h[i] - 1].obs) ObserverCall(run->h[i] - 1, event, a, b);
}
static int32_t StageRun(N3PrFrame* f, uint32_t stage) {
    const PrRun* run = g_frRun.now;
    int32_t any = 0;
    f->stage = stage;
    if (!run) return 0;
    for (int32_t i = 0; i < run->n; ++i) {
        const int32_t k = run->h[i] - 1;
        if (g_fr[k].stages & stage) any |= FrameCall(k, f, 0);
        else if (stage == N3PR_ST_FRAME && g_fr[k].obs) ObserverCall(k, N3PR_EV_FRAME, 0, 0);
        else if (FrameMissed(k, f)) FrameCall(k, f, 1);
    }
    return any;
}
static int32_t PrStage(N3PrFrame* f, uint32_t stage) {
    N3PrRates r;
    int32_t any;
    if (!f) return 0;
    f->size = (uint32_t)sizeof *f;
    f->rates = &r;
    RatesCopy(&r);
    if (stage == N3PR_ST_DRAW && f->width) PrEvent(N3PR_EV_BACKBUFFER, f->width, f->height);
    any = StageRun(f, stage);
    if (stage == N3PR_ST_FRAME && RatesTick(f)) {
        RatesCopy(&r);
        StageRun(f, N3PR_ST_RATES);
    }
    f->rates = NULL;
    return stage == N3PR_ST_DRAW && any;
}

static void TellInstalled(int32_t k) {  // on this thread if the client is free soon, else on the one that has it
    if (!(g_fr[k].stages & N3PR_ST_INSTALLED) || InterlockedCompareExchange(&g_fr[k].told, TOLD_NOW, TOLD_NO) != TOLD_NO) return;
    if (FrameEnter(k, PR_LOST_WAIT_MS)) {
        InterlockedExchange(&g_fr[k].told, TOLD_OWED);
        FrameLeave(k);
        return;
    }
    InterlockedExchange(&g_fr[k].told, TOLD_OWED);
    if (!InterlockedCompareExchange(&g_fr[k].busy, (LONG)GetCurrentThreadId(), 0)) FrameLeave(k);
}
static void PrInstalled(int32_t ok) {
    const PrRun* run;
    InterlockedExchange(&g_hook, ok ? 1 : -1);  // before the list is read: a client added from now on tells itself
    run = g_frRun.now;
    for (int32_t i = 0; run && i < run->n; ++i) TellInstalled(run->h[i] - 1);
}
static int32_t FrameSlot(int32_t order, N3PrFrameFn fn, N3PrObserverFn obs, N3PrOffFn off, void* ctx, volatile long* gate,
                         uint32_t stages, uint32_t flags, const char* owner) {
    const char* const what = fn ? "frame client" : "frame observer";
    int32_t h;
    AcquireSRWLockExclusive(&g_lock);
    h = PrAddMax(&g_frTab, order, PR_SLOTS);
    if (h) {
        g_fr[h - 1].fn = fn;
        g_fr[h - 1].obs = obs;
        g_fr[h - 1].stages = stages;
        ClientInit(&g_fr[h - 1].c, what, owner, off, ctx, gate, flags);
        Publish(&g_frRun, &g_frTab);
    }
    ReleaseSRWLockExclusive(&g_lock);
    LogAdded(h, what, owner);
    if (h && g_hook) TellInstalled(h - 1);
    return h;
}
static int32_t PrFrameAdd(const N3PrFrameClient* in, const char* owner) {
    if (!in || in->size < sizeof *in || !in->fn || !in->stages) return 0;
    return FrameSlot(in->order, in->fn, NULL, in->off, in->ctx, in->gate, in->stages, in->flags, owner);
}
static int32_t PrObserverAdd(int32_t order, N3PrObserverFn fn, void* ctx, volatile long* gate, int32_t hook, const char* owner) {
    return fn ? FrameSlot(order, NULL, fn, NULL, ctx, gate, 0, hook ? N3PR_CF_HOOK : 0, owner) : 0;
}

// ---- the device and the state ----
static void* volatile g_device;
static volatile LONG g_removed;
static volatile LONG64 g_removedAt;
static void NoteRemoved(int32_t hr) {
    LARGE_INTEGER t;
    if (InterlockedCompareExchange(&g_removed, hr, 0)) return;  // the first reason stays
    QueryPerformanceCounter(&t);
    InterlockedExchange64(&g_removedAt, t.QuadPart);
}
static void PrNoteDevice(void* d) { InterlockedExchangePointer(&g_device, d); }
static void PrForgetDevice(void* d) { InterlockedCompareExchangePointer(&g_device, NULL, d); }
static void* PrDevice(void) { return g_device; }
static void PrNoteResult(int32_t hr) { if (hr < 0 && PrIsRemoved(hr)) NoteRemoved(hr); }
static int32_t PrRemoved(void) {
    void* const d = g_device;
    int32_t hr = 0;
    if (d) {
        __try { hr = (*(int32_t(***)(void*))d)[37](d); }  // ID3D12Device::GetDeviceRemovedReason
        __except (EXCEPTION_EXECUTE_HANDLER) { hr = 0; }
        if (hr) NoteRemoved(hr);
    }
    return hr ? hr : g_removed;
}
static void PrGetState(N3PrState* out, uint32_t size) {
    N3PrState s;
    if (!out) return;
    memset(&s, 0, sizeof s);
    s.hook = g_hook;
    s.delivered = (uint32_t)g_delivers;
    s.removed_hr = g_removed;
    s.presenters = (uint32_t)g_presenters;
    s.removed_qpc = g_removedAt;
    s.frames = PrFrames();
    s.last_present = g_lastPresent;
    s.loops_direct = (uint32_t)g_loopDirect;
    s.loops_dropped = (uint32_t)g_loopDrop;
    s.bad_submits = (uint32_t)g_badSubmits;
    s.faults = (uint32_t)g_faults;
    s.slow_calls = (uint32_t)g_slow;
    s.busy_skips = (uint32_t)g_busySkips;
    memcpy(out, &s, size < sizeof s ? size : sizeof s);
}
