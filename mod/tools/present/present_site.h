// present_site.h - the hooks on the DXGI swapchain (part of present.c): one Present call runs the frame stages on the right thread and
// context, then the filters, then the original once. Which stages run where: PrPlan (present_frame_calc.h).
//
// Without frame generation the game's thread presents the DXGI swapchain. With FidelityFX the game's thread calls a proxy's Present
// once per real frame and a presenter thread presents every displayed frame, so there are two contexts: the game's, and the
// presenter's, where only DRAW runs. A context is the swapchain with its queue and device; no back buffer is kept between frames, so
// the game's ResizeBuffers is never blocked, and no swapchain reference, so its teardown is not either.
#pragma once

typedef ULONG(STDMETHODCALLTYPE* PrReleaseFn)(IDXGISwapChain*);
typedef HRESULT(STDMETHODCALLTYPE* PrPresentFn)(IDXGISwapChain*, UINT, UINT);
typedef HRESULT(STDMETHODCALLTYPE* PrPresent1Fn)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
typedef HRESULT(STDMETHODCALLTYPE* PrColorFn)(IDXGISwapChain3*, DXGI_COLOR_SPACE_TYPE);
#define SLOT_PRESENT 8
#define SLOT_PRESENT1 22
#define SLOT_RELEASE 2
#define SLOT_COLORSPACE 38
static PrPresentFn g_origPresent, g_realPresent;     // real: DXGI's own, read from its file (present_vtdisk.h), or NULL
static PrPresent1Fn g_origPresent1, g_realPresent1;
static PrColorFn g_origColor, g_realColor;
static PrPresentFn g_origProxy;
static PrReleaseFn g_origProxyRelease;
static void** volatile g_proxyVt;  // the proxy class whose Present slot is hooked
static volatile LONG g_colorSpace = DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;

typedef struct {
    IDXGISwapChain* sc;    // identity; no reference (its own Present is running whenever it is used)
    IDXGISwapChain3* sc3;  // the same object
    ID3D12CommandQueue* q; // referenced
    ID3D12Device* dev;     // referenced
    uint64_t id;           // 0 = clients were not told of it
    int32_t captured, ok;
    int32_t no_buffer;     // it gave no back buffer once: no DRAW until it is rebuilt
} PrCtx;
typedef struct { uint64_t call, context; uint32_t flags; } PrCallInfo;  // call 0: not counted (nested, a TEST, the site is off)

// ---- under g_frameLock ----
static SRWLOCK g_frameLock = SRWLOCK_INIT;
static PrCtx g_game, g_fg;
static uint64_t g_contexts;
static IDXGISwapChain* g_cur;      // the swapchain the site follows, kept while its context is not built yet or was given up
static int64_t g_curLast;
static IDXGISwapChain* g_bad[8];   // given up
static int32_t g_badNext;
static PrChurn g_gameChurn, g_fgChurn;
static int32_t g_wantQueue;        // the last build failed only because no game queue was seen yet
static int32_t g_queueWaits, g_queueWaitLogged;
static LONG g_waitSubmits;
static IDXGISwapChain* g_fgKey;    // what the presenter calls Present on; g_fg.sc may be the native one below it
static ID3D12CommandQueue* g_fgThreadQ;  // the presenter's queue g_fg was built on, NULL = the swapchain named it
static LONG g_fgEpoch;             // g_epoch when it was built
static int32_t g_fgDead, g_fgWaits;
static LONG g_fgWaitSubmits;
static int64_t g_probeAt, g_fgLogAt;
// ---- any thread ----
static volatile LONG g_siteOff;
static volatile LONG64 g_calls, g_generation = 1, g_proxyTickAt, g_fgDrawAt;
static struct { volatile LONG64 presents, drawn, not_drawn, no_context, waits, wait_us, wait_max_us; } g_fgn;  // #174105

static void SiteOff(const char* why) {
    if (!InterlockedExchange(&g_siteOff, 1)) Log(N3_LOG_ERROR, "PRESENT: %s: no frame stages for this session (the game presents as usual)%s", why, "");
}
static void SiteFault(const PrFault* f, IDXGISwapChain* sc) {
    char t[200];
    PrTraceNote(N3PR_M_PRESENT, N3PR_S_FAULT, sc, NULL, 0, 0, f->code);
    FaultText(f, t, sizeof t);
    SiteOff(t);
}

// ---- contexts ----
static N3PrFrame FrameOf(const PrCtx* c, int64_t now, uint32_t flags) {
    N3PrFrame f = {0};
    f.flags = flags | (c == &g_fg ? N3PR_FF_FG_CONTEXT : 0) | (c->captured ? N3PR_FF_QUEUE_CAPTURED : 0);
    f.context = c->id;
    f.generation = (uint64_t)g_generation;
    f.qpc = now;
    f.swapchain = c->sc3;
    f.device = c->dev;
    f.queue = c->q;
    f.color_space = g_colorSpace;
    return f;
}
static void CtxLose(PrCtx* c) {
    if (c->id) {
        N3PrFrame f = FrameOf(c, Qpc(), 0);
        PrStage(&f, N3PR_ST_CONTEXT_LOST);
    }
    InterlockedIncrement64(&g_generation);
    if (c->dev) {
        PrForgetDevice(c->dev);
        c->dev->lpVtbl->Release(c->dev);
    }
    if (c->q) c->q->lpVtbl->Release(c->q);
    memset(c, 0, sizeof *c);
    if (c == &g_fg && g_game.dev) PrNoteDevice(g_game.dev);  // the same device: still in use
}
static int32_t CtxFail(const char* what, HRESULT hr) {
    SLOG("PRESENT: %s failed (%08lX): this swapchain is left alone", what, (unsigned long)hr);
    return 0;
}
static int32_t SwapchainQueue(IDXGISwapChain* sc, ID3D12CommandQueue** out, HRESULT* hr_out) {
    IUnknown* unk = NULL;
    ID3D12CommandQueue* q = NULL;
    HRESULT hr = sc->lpVtbl->GetDevice(sc, &IID_ID3D12CommandQueue, (void**)&unk);
    if (hr_out) *hr_out = hr;
    *out = NULL;
    if (FAILED(hr) || !unk) return 0;
    // Intel XeSS-FG (libxess_fg.dll) ignores the RIID in GetDevice() and returns ID3D12Device* instead of
    // ID3D12CommandQueue*; calling slot 18 (GetDesc) on ID3D12Device* invokes CreateShaderResourceView and crashes/TDRs.
    hr = unk->lpVtbl->QueryInterface(unk, &IID_ID3D12CommandQueue, (void**)&q);
    unk->lpVtbl->Release(unk);
    if (FAILED(hr) || !q) {
        if (hr_out) *hr_out = E_NOINTERFACE;
        return 0;
    }
    *out = q;
    return 1;
}
// thread_q: the presenter's own queue, for a swapchain that names none
static int32_t CtxBuild(PrCtx* c, IDXGISwapChain* sc, ID3D12CommandQueue* thread_q, uint32_t role) {
    DXGI_SWAP_CHAIN_DESC sd = {0};
    HRESULT hr;
    g_wantQueue = 0;
    c->sc = sc;
    hr = sc->lpVtbl->QueryInterface(sc, &IID_IDXGISwapChain3, (void**)&c->sc3);
    if (FAILED(hr)) return CtxFail("QueryInterface(IDXGISwapChain3)", hr);
    c->sc3->lpVtbl->Release(c->sc3);
    if (!SwapchainQueue(sc, &c->q, &hr)) {
        c->q = NULL;
        if (!g_origEcl) return CtxFail("GetDevice(ID3D12CommandQueue), and submissions are not hooked:", hr);
        c->q = CapturedQueue(sc, thread_q, role);
        if (!c->q) {
            g_wantQueue = 1;
            if (!g_queueWaitLogged++)
                SLOG("PRESENT: swapchain %p (%s) does not name its queue (%08lX) and none of the game's was seen yet: waiting up to 600 frames",
                     (void*)sc, WHERE(*(void**)sc), (unsigned long)hr);
            return 0;
        }
        c->captured = 1;
        g_queueWaits = 0;
        g_queueWaitLogged = 0;
    }
    PrTraceNote(N3PR_M_PRESENT, N3PR_S_QUEUE, sc, c->q, 0, 0, c->captured ? 2 : 1);
    if (!QueueIsDirect(c->q)) return CtxFail("a DIRECT queue", 0);
    hr = c->q->lpVtbl->GetDevice(c->q, &IID_ID3D12Device, (void**)&c->dev);
    if (FAILED(hr)) return CtxFail("ID3D12CommandQueue::GetDevice", hr);
    PrNoteDevice(c->dev);
    c->id = ++g_contexts;
    c->ok = 1;
    sc->lpVtbl->GetDesc(sc, &sd);
    SLOG("PRESENT: context %llu: swapchain %p %ux%u format %d, %u buffers, swap effect %d, flags %X; queue %p (%s)%s, device %p",
         (unsigned long long)c->id, (void*)sc, sd.BufferDesc.Width, sd.BufferDesc.Height, (int)sd.BufferDesc.Format, sd.BufferCount,
         (int)sd.SwapEffect, sd.Flags, (void*)c->q, WHERE(*(void**)c->q), c->captured ? " taken from the submissions" : "", (void*)c->dev);
    {
        N3PrFrame f = FrameOf(c, Qpc(), 0);
        PrStage(&f, N3PR_ST_CONTEXT);
    }
    return 1;
}
static int32_t IsBad(const IDXGISwapChain* sc) {
    for (int32_t i = 0; i < 8; ++i)
        if (g_bad[i] == sc) return 1;
    return 0;
}
static void MarkBad(IDXGISwapChain* sc) { g_bad[g_badNext++ & 7] = sc; }
// A wait for a queue counts only presents during which the game submitted: in a loading hitch the presenter repeats frames (#215).
// 1 = still waiting, 0 = 600 such presents went by.
static int32_t WaitsForQueue(int32_t* waits, LONG* seen) {
    const LONG n = g_gameSubmits;
    const int32_t counted = n != *seen;
    *seen = n;
    return !counted || ++*waits < 600;
}

// ---- drawing ----
static int32_t Draw(PrCtx* c, N3PrFrame* f) {  // 1 = a client drew
    typedef D3D12_RESOURCE_DESC*(STDMETHODCALLTYPE * DescFn)(ID3D12Resource*, D3D12_RESOURCE_DESC*);  // see QueueIsDirect
    D3D12_RESOURCE_DESC d;
    ID3D12Resource* bb = NULL;
    int32_t drawn;
    HRESULT hr;
    if (c->no_buffer) return 0;
    f->buffer_index = c->sc3->lpVtbl->GetCurrentBackBufferIndex(c->sc3);
    hr = c->sc->lpVtbl->GetBuffer(c->sc, f->buffer_index, &IID_ID3D12Resource, (void**)&bb);
    if (FAILED(hr) || !bb) {
        c->no_buffer = 1;
        SLOG("PRESENT: GetBuffer(%u) failed (%08lX): nothing is drawn on this swapchain", f->buffer_index, (unsigned long)hr);
        return 0;
    }
    ((DescFn)(*(void***)bb)[10])(bb, &d);
    f->back_buffer = bb;
    f->width = (uint32_t)d.Width;
    f->height = d.Height;
    f->format = (uint32_t)d.Format;
    drawn = PrStage(f, N3PR_ST_DRAW);
    f->back_buffer = NULL;
    bb->lpVtbl->Release(bb);
    return drawn;
}

// ---- a frame-generation proxy (#154769, #172664) ----
// With FidelityFX the engine's swapchain is a proxy inside the game's exe, whose Present never reaches the DXGI hook on the game's
// thread. Its class is hooked too, once it is seen: that call is the game's real frame, on the game's thread and queue.
static HRESULT STDMETHODCALLTYPE HkPresent(IDXGISwapChain* sc, UINT sync, UINT flags);
static HRESULT STDMETHODCALLTYPE HkProxyPresent(IDXGISwapChain* sc, UINT sync, UINT flags);
static ULONG STDMETHODCALLTYPE HkProxyRelease(IDXGISwapChain* sc);
static int32_t PatchSlot(void** slot, void* hook, void** orig, const char* name);
static void ProbeProxy(void) {
    static volatile LONG busy;
    static void* last;
    static int32_t logged;
    void* sc;
    void *vt, *present;
    if (InterlockedExchange(&busy, 1)) return;
    sc = GameChain();
    if (!sc || sc == last) { InterlockedExchange(&busy, 0); return; }
    last = sc;
    if (!ReadPtr(sc, &vt) || !ReadPtr((void**)vt + SLOT_PRESENT, &present) || present == (void*)HkPresent || present == (void*)HkProxyPresent) {
        InterlockedExchange(&busy, 0);
        return;
    }
    if (!ModuleAt(vt)) { InterlockedExchange(&busy, 0); return; }  // the vtable is in no module: not a swapchain class
    if (g_proxyVt && g_proxyVt != (void**)vt) {
        if (!logged++) SLOG("PRESENT: the game's swapchain %p is of another class (%s): only the first proxy class is hooked", sc, WHERE(vt));
        InterlockedExchange(&busy, 0);
        return;
    }
    PatchSlot((void**)vt + SLOT_RELEASE, (void*)HkProxyRelease, (void**)&g_origProxyRelease, "frame-generation proxy Release");
    if (PatchSlot((void**)vt + SLOT_PRESENT, (void*)HkProxyPresent, (void**)&g_origProxy, "frame-generation proxy Present")) {
        g_proxyVt = (void**)vt;
        SLOG("PRESENT: frame-generation proxy: the game presents swapchain %p (%s), these are the real frames", sc, WHERE(vt));
    }
    InterlockedExchange(&busy, 0);
}

// ---- the game's frame ----
static int32_t GameRebuild(IDXGISwapChain* sc, uint32_t role, int64_t now) {  // 1 = there is a context
    CtxLose(&g_game);
    if (PrChurning(&g_gameChurn, now, g_freq)) {
        SiteOff("the presenting swapchain or its queue changed 16 times in 30 s");
        return 0;
    }
    if (!CtxBuild(&g_game, sc, NULL, role)) {
        CtxLose(&g_game);
        if (g_wantQueue && WaitsForQueue(&g_queueWaits, &g_waitSubmits)) return 0;  // not a failure: again next frame
        if (g_wantQueue) SLOG("PRESENT: no DIRECT queue for swapchain %p after 600 frames: it is left alone", (void*)sc);
        PrChurnNote(&g_gameChurn, now);
        MarkBad(sc);
        return 0;
    }
    PrChurnNote(&g_gameChurn, now);
    return 1;
}
static int32_t GameContext(IDXGISwapChain* sc, uint32_t role, int64_t now) {  // 1 = g_game may be used on this thread
    ID3D12CommandQueue* q = g_game.q;
    if (sc == g_cur) g_curLast = now;
    if (sc != g_game.sc) {
        if (IsBad(sc)) return 0;
        if (sc != g_cur) {
            // Another swapchain presents: followed once the old one is quiet. A proxy takes over at once (the chain it feeds never goes
            // quiet), and so does any chain after one that was given up.
            if (g_cur && !IsBad(g_cur) && PrSecs(now - g_curLast, g_freq) < 1.0 && !t_site.proxy_call) return 0;
            if (g_cur) {
                SLOG("PRESENT: presenting swapchain changed %p -> %p", (void*)g_cur, (void*)sc);
                InterlockedIncrement(&g_epoch);
                CensusStart("after a swapchain change");
            }
            g_cur = sc;
            g_curLast = now;
            g_queueWaits = 0;  // each chain gets its own wait
            g_queueWaitLogged = 0;
            g_waitSubmits = g_gameSubmits;
        }
        return GameRebuild(sc, role, now);
    }
    if (!g_game.ok) return 0;
    // the same address can be a new swapchain: its queue tells
    if (!g_game.captured) {
        q = NULL;
        if (!SwapchainQueue(sc, &q, NULL)) return 0;
        q->lpVtbl->Release(q);
    } else if (OwnQueue()) {
        q = OwnQueue();
    } else if (role) {
        // A presenter without a queue of its own: the context is the game thread's and stays, but the game's queue must not be used from here.
        static int32_t logged;
        if (!logged++) SLOG("PRESENT: this frame-generation presenter has no DIRECT queue of its own yet: the game's is not used from it");
        return 0;
    }
    if (q == g_game.q) return 1;
    SLOG("PRESENT: swapchain %p now presents on another queue (%p -> %p)", (void*)sc, (void*)g_game.q, (void*)q);
    CtxLose(&g_game);
    if (!PrChurning(&g_gameChurn, now, g_freq)) {
        PrChurnNote(&g_gameChurn, now);
        if (CtxBuild(&g_game, sc, NULL, role)) return 1;
        CtxLose(&g_game);
    } else {
        SLOG("PRESENT: its queue changed 16 times in 30 s: it is left alone");
    }
    MarkBad(sc);
    return 0;
}
static void FgLog(int64_t now) {  // every 30 s while the presenter presents: did each displayed frame get its drawing (#174105)
    static LONG64 was[6];
    const LONG64 n[6] = {g_fgn.presents, g_fgn.drawn, g_fgn.not_drawn, g_fgn.no_context, g_fgn.waits, g_fgn.wait_us};
    LONG64 max_us, d[6];
    if (!g_fgLogAt) g_fgLogAt = now;
    if (PrSecs(now - g_fgLogAt, g_freq) < 30.0) return;
    g_fgLogAt = now;
    max_us = InterlockedExchange64(&g_fgn.wait_max_us, 0);
    for (int32_t i = 0; i < 6; ++i) {
        d[i] = n[i] - was[i];
        was[i] = n[i];
    }
    if (d[0])
        SLOG("PRESENT: frames of the frame-generation presenter, 30 s: %lld, drawn on %lld, not drawn %lld, no context %lld; waited for the game's "
             "thread %lld times (average %lld us, longest %lld us)", d[0], d[1], d[2], d[3], d[4], d[4] ? d[5] / d[4] : 0, max_us);
}
static void GameStages(IDXGISwapChain* sc, PrCallInfo* pc, int64_t now) {
    const uint32_t window = g_windows, role = pc->flags & (N3PR_FF_FSR | N3PR_FF_FOREIGN);
    ID3D12CommandQueue* pq;
    N3PrFrame f;
    CensusDump(now);
    if (!GameContext(sc, role, now)) return;
    f = FrameOf(&g_game, now, pc->flags);
    if (GameTicks(&f.ticks)) f.flags |= N3PR_FF_TICKS;
    f.call = pc->call;
    pc->flags = f.flags;
    pc->context = f.context;
    pq = t_site.proxy_call ? ProxyQueueFor(g_game.dev) : NULL;
    f.proxy_queue = pq;
    PrStage(&f, N3PR_ST_FRAME);
    if (g_windows != window) {  // the presenter runs and the game's thread presents nothing: it presents a proxy not hooked yet
        N3PrRates r;
        RatesCopy(&r);
        if (r.presenter_recent && r.game_thread < 5.0) ProbeProxy();
    }
    FgLog(now);
    PrStage(&f, N3PR_ST_TICK);
    if (t_site.proxy_call) {
        t_site.proxy_ticked = 1;
        InterlockedExchange64(&g_proxyTickAt, now);
    }
    PrStage(&f, N3PR_ST_BEFORE_DRAW);
    if (!PrDrawsGame(t_site.proxy_call, g_fgDrawAt, now, g_freq)) t_site.proxy_undrawn = 1;
    else if (Draw(&g_game, &f)) pc->flags |= N3PR_FF_DRAWN;
    if (pq) pq->lpVtbl->Release(pq);
}

// ---- the presenter's frame: DRAW on every displayed one, real or generated (#173519) ----
// Streamline wraps the presenter's swapchain and names no queue; its base interface gives the native one, which does.
// queue: identity only, no reference.
static IDXGISwapChain* ChainWithQueue(IDXGISwapChain* sc, ID3D12CommandQueue** queue, HRESULT* base_hr, HRESULT* dev_hr) {
    static const GUID kStreamlineBase = {0xADEC44E2, 0x61F0, 0x45C3, {0xAD, 0x9F, 0x1B, 0x37, 0x37, 0x92, 0x84, 0xFF}};
    IDXGISwapChain* c[2] = {sc, NULL};
    IUnknown* base = NULL;
    *dev_hr = E_FAIL;
    *queue = NULL;
    *base_hr = sc->lpVtbl->QueryInterface(sc, &kStreamlineBase, (void**)&base);
    if (SUCCEEDED(*base_hr) && base) {
        if (SUCCEEDED(base->lpVtbl->QueryInterface(base, &IID_IDXGISwapChain, (void**)&c[1])) && c[1]) c[1]->lpVtbl->Release(c[1]);  // the wrapper keeps it
        else c[1] = NULL;
        base->lpVtbl->Release(base);
    }
    for (int32_t i = 0; i < 2 && c[i]; ++i) {
        ID3D12CommandQueue* q = NULL;
        int32_t direct;
        if (!SwapchainQueue(c[i], &q, dev_hr)) continue;
        direct = QueueIsDirect(q);
        q->lpVtbl->Release(q);
        if (direct) {
            *queue = q;
            return c[i];
        }
    }
    return NULL;
}
// Is g_fg still what this swapchain presents on? The same address can be a new swapchain, and a queue that was taken from the presenter's
// calls can be retired with the game's old swapchain (g_epoch); a retired queue removes the device (#215).
static int32_t FgSame(IDXGISwapChain* sc, IDXGISwapChain* named, ID3D12CommandQueue* named_q, ID3D12CommandQueue* own) {
    if (!g_fg.ok || g_fgKey != sc) return 0;
    if (named) return named == g_fg.sc && named_q == g_fg.q;
    return g_fgThreadQ && (own ? own == g_fgThreadQ : g_fgEpoch == g_epoch);
}
static int32_t FgContext(IDXGISwapChain* sc, uint32_t role, int64_t now) {
    ID3D12CommandQueue* const own = PresenterQueue();
    HRESULT base_hr, dev_hr;
    ID3D12CommandQueue* named_q;
    IDXGISwapChain* named;
    int32_t want, waits, logged, ok;
    if (g_fgDead || !g_game.ok) return 0;
    named = ChainWithQueue(sc, &named_q, &base_hr, &dev_hr);
    if (FgSame(sc, named, named_q, own)) return 1;
    if (g_fg.sc) CtxLose(&g_fg);
    g_fgKey = NULL;
    g_fgThreadQ = NULL;
    InterlockedExchange64(&g_fgDrawAt, 0);
    if (!named && !own && WaitsForQueue(&g_fgWaits, &g_fgWaitSubmits)) return 0;  // right after the start it has made no queue call yet
    if ((!named && !own) || IsBad(sc) || PrChurning(&g_fgChurn, now, g_freq)) {
        SLOG("PRESENT: presenter swapchain %p (%s) %s (Streamline base %08lX, GetDevice %08lX): drawing on real frames only", (void*)sc,
             WHERE(*(void**)sc), named || own ? "was rebuilt too often" : "has no DIRECT queue that can be seen", (unsigned long)base_hr,
             (unsigned long)dev_hr);
        g_fgDead = 1;
        return 0;
    }
    PrChurnNote(&g_fgChurn, now);
    want = g_wantQueue, waits = g_queueWaits, logged = g_queueWaitLogged;  // these belong to the game's context
    ok = CtxBuild(&g_fg, named ? named : sc, named ? NULL : own, role);
    g_wantQueue = want, g_queueWaits = waits, g_queueWaitLogged = logged;
    if (!ok) {
        CtxLose(&g_fg);
        SLOG("PRESENT: no context on the presenter's swapchain %p: drawing on real frames only", (void*)sc);
        g_fgDead = 1;
        return 0;
    }
    g_fgKey = sc;
    g_fgEpoch = g_epoch;
    g_fgWaits = 0;  // the next start of frame generation gets its own wait
    if (g_fg.captured) g_fgThreadQ = own;
    SLOG("PRESENT: drawing on every displayed frame, swapchain %p (%s), queue %p from %s", (void*)sc,
         !named ? "wrapped" : named == sc ? "native" : "Streamline's native one", (void*)g_fg.q,
         !g_fg.captured ? "the swapchain" : own == OwnQueue() ? "the presenter's submissions" : "the presenter's wait");
    return 1;
}
static void FgFrame(IDXGISwapChain* sc, PrCallInfo* pc, int64_t now) {
    N3PrFrame f;
    InterlockedIncrement64(&g_fgn.presents);
    pc->flags |= N3PR_FF_FG_CONTEXT;
    if (!FgContext(sc, pc->flags & (N3PR_FF_FSR | N3PR_FF_FOREIGN), now)) {
        InterlockedIncrement64(&g_fgn.no_context);
        return;
    }
    f = FrameOf(&g_fg, now, pc->flags);
    f.call = pc->call;
    pc->flags = f.flags;
    pc->context = f.context;
    if (!Draw(&g_fg, &f)) {
        InterlockedIncrement64(&g_fgn.not_drawn);
        return;
    }
    pc->flags |= N3PR_FF_DRAWN;
    InterlockedExchange64(&g_fgDrawAt, now);
    InterlockedIncrement64(&g_fgn.drawn);
}

// A frame that the proxy presents itself, on the game's thread, on the swapchain the presenter draws on (XeSS-FG: every second one). It is
// drawn on the presenter's context, whose queue the swapchain presents on; nothing is built here, and the presenter's clock
// (g_fgDrawAt) is left alone: when the presenter stops, the game's own drawing takes over as before.
static void InlineFrame(IDXGISwapChain* sc, PrCallInfo* pc, int64_t now) {
    HRESULT base_hr, dev_hr;
    ID3D12CommandQueue* named_q;
    IDXGISwapChain* named;
    N3PrFrame f;
    InterlockedIncrement64(&g_fgn.presents);
    if (g_fgDead || !g_fg.ok || g_fgKey != sc) {
        InterlockedIncrement64(&g_fgn.no_context);
        return;
    }
    named = ChainWithQueue(sc, &named_q, &base_hr, &dev_hr);
    if (!FgSame(sc, named, named_q, NULL)) {
        InterlockedIncrement64(&g_fgn.no_context);
        return;
    }
    f = FrameOf(&g_fg, now, pc->flags);
    f.call = pc->call;
    pc->flags = f.flags;
    pc->context = f.context;
    if (Draw(&g_fg, &f)) {
        pc->flags |= N3PR_FF_DRAWN;
        InterlockedIncrement64(&g_fgn.drawn);
    } else InterlockedIncrement64(&g_fgn.not_drawn);
}

// ---- one call ----
// One thread at a time runs stages. Others just present, except the presenter while the game's thread ticks: every displayed frame
// has to be drawn, or the drawing flickers (#174105), so it waits a little.
static int32_t FrameLock(int32_t wait, int64_t now) {
    int64_t us;
    if (TryAcquireSRWLockExclusive(&g_frameLock)) return 1;
    if (!wait) return 0;
    for (;;) {
        const int32_t got = TryAcquireSRWLockExclusive(&g_frameLock) != 0;
        us = (Qpc() - now) * 1000000 / g_freq;
        if (got) break;
        if (us >= PR_DRAW_WAIT_MS * 1000) {
            InterlockedIncrement64(&g_fgn.presents);
            InterlockedIncrement64(&g_fgn.no_context);
            return 0;
        }
        if (!SwitchToThread()) YieldProcessor();
    }
    InterlockedIncrement64(&g_fgn.waits);
    InterlockedAdd64(&g_fgn.wait_us, us);
    if (us > g_fgn.wait_max_us) g_fgn.wait_max_us = us;  // under the lock
    return 1;
}
static void ToldThread(uint32_t role) {
    typedef HRESULT(WINAPI * GetDescFn)(HANDLE, PWSTR*);
    const HMODULE k = GetModuleHandleW(L"kernelbase.dll");
    const GetDescFn get = k ? (GetDescFn)(void*)GetProcAddress(k, "GetThreadDescription") : NULL;
    PWSTR w = NULL;
    t_site.told = 1;
    if (!get || FAILED(get(GetCurrentThread(), &w))) w = NULL;
    SLOG("PRESENT: Present comes from thread %lu \"%ls\"%s", GetCurrentThreadId(), w ? w : L"",
         role & N3PR_FF_FSR ? ", FidelityFX's presenter" : role ? ", no game code on its stack: a frame-generation presenter" : "");
    if (w) LocalFree(w);
}
static void BeforePresent(IDXGISwapChain* sc, UINT flags, PrCallInfo* pc) {
    PrPlanIn in = {0};
    PrFault ft = {0};
    in.depth = t_site.depth;
    in.test = (flags & DXGI_PRESENT_TEST) != 0;
    if (!PrPlan(&in)) return;
    in.in_proxy = t_site.in_proxy;
    in.proxy_ticked = t_site.proxy_ticked;
    in.proxy_undrawn = t_site.proxy_undrawn;
    in.freq = g_freq;
    in.now = Qpc();
    in.role = PrNoteCall(sc, in.now, in.in_proxy ? N3PR_SRC_BOTTOM_NESTED : N3PR_SRC_BOTTOM);
    if (!t_site.told) ToldThread(in.role);
    if (g_siteOff) return;
    pc->call = (uint64_t)InterlockedIncrement64(&g_calls);
    pc->flags = in.role;
    in.proxy_tick = g_proxyTickAt;
    if (!FrameLock(PrPlan(&in) & (PR_PLAN_FG_DRAW | PR_PLAN_INLINE_DRAW), in.now)) return;
    __try {
        int32_t plan;
        if (in.role && !g_proxyVt && PrSecs(in.now - g_probeAt, g_freq) >= 0.25) {  // the game's thread may never come here again
            g_probeAt = in.now;
            ProbeProxy();
        }
        in.proxy_tick = g_proxyTickAt;  // may have moved while this thread waited
        plan = PrPlan(&in);
        if (plan & PR_PLAN_STAGES) GameStages(sc, pc, in.now);
        else if (plan & PR_PLAN_FG_DRAW) FgFrame(sc, pc, in.now);
        else if (plan & PR_PLAN_INLINE_DRAW) InlineFrame(sc, pc, in.now);
    } __except (Guard(GetExceptionInformation(), &ft)) { SiteFault(&ft, sc); }
    ReleaseSRWLockExclusive(&g_frameLock);
}
static void BeforeProxyPresent(IDXGISwapChain* sc, uint32_t role, PrCallInfo* pc) {
    PrFault ft = {0};
    t_site.proxy_ticked = 0;
    t_site.proxy_undrawn = 0;
    if (g_siteOff) return;
    pc->call = (uint64_t)InterlockedIncrement64(&g_calls);
    pc->flags = role | N3PR_FF_PROXY;
    if (t_site.depth || !FrameLock(0, 0)) return;  // busy: the DXGI Present inside this one may run the stages
    t_site.proxy_call = 1;
    __try { GameStages(sc, pc, Qpc()); }
    __except (Guard(GetExceptionInformation(), &ft)) { SiteFault(&ft, sc); }
    t_site.proxy_call = 0;
    ReleaseSRWLockExclusive(&g_frameLock);
}
// Nothing is locked here: another thread may have replaced the context meanwhile (generation tells).
static void AfterPresent(IDXGISwapChain* sc, const PrCallInfo* pc, HRESULT hr) {
    N3PrFrame f = {0};
    PrNoteResult(hr);
    if (!pc->call) return;
    f.flags = pc->flags;
    f.result = hr;
    f.call = pc->call;
    f.context = pc->context;
    f.generation = (uint64_t)g_generation;
    f.qpc = Qpc();
    f.swapchain = sc;
    PrStage(&f, N3PR_ST_PRESENTED);
}

// ---- the hooks ----
// step: PrLoopEnter's answer. 1 = the caller makes the direct call, 0 = the call is dropped (S_OK).
static void* CleanEntry(void* fn) {  // asked only inside a loop; made once per function (Present, Present1, SetColorSpace1)
    static struct { void* volatile fn; void* volatile entry; } had[4];
    static SRWLOCK lock = SRWLOCK_INIT;
    void* r = fn;
    AcquireSRWLockExclusive(&lock);
    for (int32_t i = 0; i < 4; ++i) {
        if (had[i].fn && had[i].fn != fn) continue;
        if (!had[i].fn) {
            had[i].entry = CleanMake(fn);
            had[i].fn = fn;
            SLOG("PRESENT: %s is %s", WHERE(fn), had[i].entry == fn ? "called as it is (no clean start could be made)" : "called past the other overlay's patch from now on");
        }
        r = had[i].entry;
        break;
    }
    ReleaseSRWLockExclusive(&lock);
    return r;
}
// *real becomes DXGI's function without the other overlay's patch when it can be had (CleanEntry): the picture stays when nothing but
// dropped calls came back from DXGI's own, patched one.
static int32_t CutLoop(int32_t kind, int32_t step, const char* name, const void* orig, void** real_io) {
    static volatile LONG said[2][2];
    const void* const real = *real_io;
    const int32_t drop = step == N3PR_LOOP_DROP;
    if (!InterlockedExchange(&said[kind][drop], 1)) {
        if (drop) SLOG("PRESENT: %s still loops after the direct DXGI call (DXGI itself is patched by another overlay, %s): the nested call is dropped", name, WHERE(real));
        else SLOG("PRESENT: %s keeps coming back on one thread (another overlay's hook, %s): DXGI is called directly%s", name, WHERE(orig),
                  real ? "" : " - its address is not known, the call is skipped");
    }
    if (drop || !real) return 0;
    *real_io = CleanEntry(*real_io);
    return 1;
}
// The one path of every Present and Present1: arguments and results pass unchanged; one more call only when DXGI refused what a
// filter rewrote.
static HRESULT OnPresent(IDXGISwapChain* sc, UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS* p, int32_t one, const void* caller) {
#define ORIGINAL(s, f) (one ? g_origPresent1((IDXGISwapChain1*)sc, s, f, p) : g_origPresent(sc, s, f))
    const void* const orig = one ? (const void*)g_origPresent1 : (const void*)g_origPresent;
    const int32_t step = PrLoopEnter(N3PR_LOOP_PRESENT);
    HRESULT hr = S_OK;
    ++t_site.depth;
    if (step) {
        void* real = one ? (void*)g_realPresent1 : (void*)g_realPresent;
        if (CutLoop(N3PR_LOOP_PRESENT, step, one ? "Present1" : "Present", orig, &real))
            hr = one ? ((PrPresent1Fn)real)((IDXGISwapChain1*)sc, sync, flags, p) : ((PrPresentFn)real)(sc, sync, flags);
    } else {
        N3PrCallBuf buf, *tr = NULL;
        PrCallInfo pc = {0};
        uint32_t s2 = sync, f2 = flags;
        int32_t rewritten = 0, pass = 0;
        if (PrTraceOn()) {
            memset(&buf, 0, sizeof buf);
            tr = &buf;
            PrTraceBegin(tr, sc, one ? N3PR_M_PRESENT1 : N3PR_M_PRESENT, sync, flags, (uint32_t)t_site.depth, orig, caller, p);
            pass = PrTracePass();
        }
        PrTraceMark(tr, N3PR_S_OVERLAY, sync, flags);
        if (!pass) BeforePresent(sc, flags, &pc);
        PrTraceMark(tr, N3PR_S_FILTER, sync, flags);
        if (!pass && t_site.depth == 1 && !(flags & DXGI_PRESENT_TEST))
            rewritten = PrFilter(sc, &s2, &f2, caller, !t_thr.known ? -1 : (t_thr.role & N3PR_FF_FSR) != 0);
        if (!rewritten) s2 = sync, f2 = flags;
        PrTraceMark(tr, N3PR_S_ORIGINAL, s2, f2);
        hr = ORIGINAL(s2, f2);
        PrTraceResult(tr, hr, sc);
        if (rewritten && hr == DXGI_ERROR_INVALID_CALL) {
            PrRefused(sc, hr);
            PrTraceMark(tr, N3PR_S_RETRY, sync, flags);
            hr = ORIGINAL(sync, flags);
            PrTraceResult(tr, hr, sc);
        }
        AfterPresent(sc, &pc, hr);
        PrTraceEnd(tr);
    }
    --t_site.depth;
    PrLoopLeave(N3PR_LOOP_PRESENT);
    return hr;
#undef ORIGINAL
}
static HRESULT STDMETHODCALLTYPE HkPresent(IDXGISwapChain* sc, UINT sync, UINT flags) { return OnPresent(sc, sync, flags, NULL, 0, _ReturnAddress()); }
static HRESULT STDMETHODCALLTYPE HkPresent1(IDXGISwapChain1* sc, UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS* p) {
    return OnPresent((IDXGISwapChain*)sc, sync, flags, p, 1, _ReturnAddress());
}
// When it quits (and when frame generation is switched), the game's main thread releases the proxy and destroys its context without
// waiting for its present thread, which can still be in the proxy's Present: its own wait for that thread comes later, with the device.
// XeSS-FG waits there up to 1 s for a frame and then calls through what was destroyed (libxess_fg.dll, read of 0). So the game's
// Release waits until that Present is back, as the game itself does everywhere else (a loop on "still presenting").
#ifndef PR_RELEASE_WAIT_MS
#define PR_RELEASE_WAIT_MS 5000  // never for ever: the Present could need the thread that waits here
#endif
static __declspec(thread) int32_t t_presenting;  // this thread is one of them
static volatile LONG g_proxyIn;  // threads in the proxy's Present
static IDXGISwapChain* volatile g_proxySc;  // the last one that was presented
static int32_t FromExe(const void* code) {
    HMODULE m = NULL;
    return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)code, &m) && m == GetModuleHandleW(NULL);
}
static ULONG STDMETHODCALLTYPE HkProxyRelease(IDXGISwapChain* sc) {
    // not the proxy's own threads: a Present may be waiting for them
    if (g_proxyIn && g_proxySc == sc && !t_presenting && FromExe(_ReturnAddress())) {
        const uint64_t t0 = GetTickCount64();
        uint64_t ms = 0;
        while (g_proxyIn && (ms = GetTickCount64() - t0) < PR_RELEASE_WAIT_MS)
            if (!SwitchToThread()) YieldProcessor();
        SLOG("PRESENT: the game released its frame-generation swapchain %p while it was presenting: %s %llu ms", (void*)sc,
             g_proxyIn ? "gave up waiting after" : "waited", (unsigned long long)ms);
    }
    return g_origProxyRelease(sc);
}
static HRESULT ProxyPresent(IDXGISwapChain* sc, UINT sync, UINT flags) {
    PrSiteTls* const t = &t_site;
    PrCallInfo pc = {0};
    uint32_t role;
    UINT shown = 0;
    HRESULT hr;
    role = PrNoteCall(sc, Qpc(), t->in_proxy || t->depth ? N3PR_SRC_PROXY_AGAIN : N3PR_SRC_PROXY);
    if (t->in_proxy) return g_origProxy(sc, sync, flags);  // re-entered: the outer call owns this frame
    // Asked before the call: the game may give the swapchain back inside it. FidelityFX, XeSS-FG and Streamline all pass it on to DXGI's.
    if (SUCCEEDED(sc->lpVtbl->GetLastPresentCount(sc, &shown))) PrNoteShown(sc, shown);
    BeforeProxyPresent(sc, role, &pc);
    t->in_proxy = 1;
    t->proxy_waited = 0;
    hr = g_origProxy(sc, sync, flags);
    t->in_proxy = 0;
    t->proxy_ticked = 0;
    AfterPresent(sc, &pc, hr);
    return hr;
}
static HRESULT STDMETHODCALLTYPE HkProxyPresent(IDXGISwapChain* sc, UINT sync, UINT flags) {
    HRESULT hr;
    if (flags & DXGI_PRESENT_TEST) return g_origProxy(sc, sync, flags);
    if (t_presenting) return ProxyPresent(sc, sync, flags);
    g_proxySc = sc;
    t_presenting = 1;
    InterlockedIncrement(&g_proxyIn);  // before anything touches the swapchain
    hr = ProxyPresent(sc, sync, flags);
    InterlockedDecrement(&g_proxyIn);
    t_presenting = 0;
    return hr;
}
static HRESULT STDMETHODCALLTYPE HkColorSpace(IDXGISwapChain3* sc, DXGI_COLOR_SPACE_TYPE cs) {
    const int32_t step = PrLoopEnter(N3PR_LOOP_COLORSPACE);
    HRESULT hr = S_OK;
    if (step) {
        void* real = (void*)g_realColor;
        if (CutLoop(N3PR_LOOP_COLORSPACE, step, "SetColorSpace1", (const void*)g_origColor, &real)) hr = ((PrColorFn)real)(sc, cs);
    } else {
        PrTraceNote(N3PR_M_COLORSPACE, N3PR_S_ENTER, sc, (const void*)g_origColor, 0, 0, (uint64_t)cs);
        hr = g_origColor(sc, cs);
        PrTraceNote(N3PR_M_COLORSPACE, N3PR_S_RETURNED, sc, (const void*)g_origColor, hr, 1, (uint64_t)cs);
        if (SUCCEEDED(hr) && InterlockedExchange(&g_colorSpace, (LONG)cs) != (LONG)cs) SLOG("PRESENT: swapchain %p color space -> %d", (void*)sc, (int)cs);
    }
    PrLoopLeave(N3PR_LOOP_COLORSPACE);
    return hr;
}
