// ---- [Latency] MaxFrameLatency: IDXGISwapChain2::SetMaximumFrameLatency on every presenting swapchain that was created
// with DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT (the game's FG chain: flags 0x842). Re-checked every 2 s
// and on a setting change, so swapchain rebuilds (FG toggle, resize) get it again; 0 restores the game's own value.
struct LatEntry {
    IDXGISwapChain* sc = nullptr;
    int64_t checked = 0;
    int want = -1, game = 0, cur = 0, applied = 0, state = 0;
};
LatEntry g_lat[4];
IDXGISwapChain* g_latLast = nullptr;  // the swapchain the menu reports

void ApplyLatency(IDXGISwapChain* sc, int64_t now) {
    LatEntry* e = nullptr;
    for (LatEntry& x : g_lat)
        if (x.sc == sc) e = &x;
    const bool fresh = e == nullptr;
    if (fresh) {
        e = &g_lat[0];
        for (LatEntry& x : g_lat)
            if (x.checked < e->checked) e = &x;  // reuse the least recently checked entry
        *e = LatEntry{};
        e->sc = sc;
    }
    g_latLast = sc;
    const int want = g_cfg.maxLatency;
    if (!fresh && e->want == want && Secs(now - e->checked) < 2.0) return;
    const bool wantChanged = e->want != want;
    e->checked = now;
    e->want = want;
    const bool wasNa = e->state == 2;  // not applicable last time: re-checked quietly (the address may be a new chain)
    IDXGISwapChain2* s2 = nullptr;
    if (FAILED(sc->QueryInterface(IID_PPV_ARGS(&s2))) || !s2) {
        if (want && !wasNa) OLOG("MaxFrameLatency: swapchain %p has no IDXGISwapChain2 - not applicable", (void*)sc);
        e->state = 2;
        return;
    }
    DXGI_SWAP_CHAIN_DESC1 d{};
    if (FAILED(s2->GetDesc1(&d)) || !(d.Flags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT)) {
        if (!wasNa) OLOG("MaxFrameLatency: swapchain %p (flags %X) was not created with FRAME_LATENCY_WAITABLE_OBJECT - not applicable%s",
             (void*)sc, d.Flags, want ? "" : " (setting is 0 anyway)");
        e->state = 2;
        s2->Release();
        return;
    }
    UINT cur = 0;
    if (FAILED(s2->GetMaximumFrameLatency(&cur))) cur = 0;
    if (fresh || wasNa || (int)cur != e->applied) {  // first look, or the game (or a rebuilt chain) changed it: that is its value
        if (!fresh) OLOG("MaxFrameLatency: swapchain %p value is now %u (set by the game)", (void*)sc, cur);
        else OLOG("MaxFrameLatency: swapchain %p (flags %X) - the game's maximum frame latency is %u", (void*)sc, d.Flags, cur);
        e->game = (int)cur;
    }
    const int target = want ? want : e->game;
    if (target > 0 && (int)cur != target) {
        const HRESULT hr = s2->SetMaximumFrameLatency((UINT)target);
        OLOG("MaxFrameLatency: swapchain %p %u -> %d (%s)%s", (void*)sc, cur, target, want ? "setting" : "game's value restored",
             SUCCEEDED(hr) ? "" : " FAILED");
        if (SUCCEEDED(hr)) cur = (UINT)target;
    } else if (wantChanged && !fresh) {
        OLOG("MaxFrameLatency: swapchain %p stays %u", (void*)sc, cur);
    }
    e->applied = (int)cur;
    e->cur = (int)cur;
    e->state = 1;
    s2->Release();
}

// GH #215: the swapchain the overlay follows, kept while its context is not built yet (waiting for a queue) or was
// given up (MarkBad): the next chain still counts as a change, so captures from this one are dropped then.
IDXGISwapChain* g_curSc = nullptr;
int64_t g_curLast = 0;
LONG g_waitSubmits = 0;  // g_gameSubmits at the last counted queue wait

void OnPresent(IDXGISwapChain* sc, cover_present::Ticket* cover) {
    const int64_t now = Qpc();
    EclDiagMaybeDump(now);
    if (sc == g_curSc) g_curLast = now;
    if (sc != g_ctx.sc) {
        if (IsBad(sc)) return;
        if (sc != g_curSc) {
            // another swapchain is presenting: switch only when the current one went quiet (e.g. FG toggled -> new
            // chain). #172664: the FG proxy's game-thread present takes over at once (the bottom chain it feeds never
            // goes quiet).
            // A given-up (MarkBad) chain that keeps presenting does not hold the overlay: the next chain takes over at once.
            if (g_curSc && !IsBad(g_curSc) && Secs(now - g_curLast) < 1.0 && !t_inProxyCall) return;
            if (g_curSc) {
                OLOG("presenting swapchain changed %p -> %p", (void*)g_curSc, (void*)sc);
                InterlockedIncrement(&g_qEpoch);  // GH #215: queue captures from the old chain are not used for the new one
                EclDiagStart("after a presenting-swapchain change");
            }
            g_curSc = sc;
            g_curLast = now;
            g_queueWaits = 0;  // each chain gets its own wait budget
            g_queueWaitLogged = false;
            g_waitSubmits = g_gameSubmits;
        }
        DestroyCtx(g_ctx);
        g_st = Stats{};
        if (Churning(g_ctxChurn, now)) {
            OLOG("swapchain switched %d times in %.0f s - overlay disabled", kChurnBuilds, kChurnSecs);
            InterlockedExchange(&g_disabled, 1);
            return;
        }
        if (!BuildCtx(g_ctx, sc)) {
            DestroyCtx(g_ctx);
            if (g_needQueue) {
                // presenting thread has not submitted yet - try again next frame (not a failure). Only presents with
                // game work since the last one count toward the 600 (GH #215: a loading hitch is not a missing queue).
                const LONG gs = g_gameSubmits;
                const bool counted = gs != g_waitSubmits;
                g_waitSubmits = gs;
                if (!counted || ++g_queueWaits < 600) {
                    --g_ctxBuilds;
                    return;
                }
            }
            NoteBuild(g_ctxChurn, now);
            if (g_needQueue)
                OLOG("no %s DIRECT queue after 600 frames - overlay off for this swapchain%s",
                     t_isFsr ? "FSR-presenter" : t_foreign ? "frame-generation-presenter" : "presenting-thread",
                     (!t_isFsr && !AnyDirectQ()) ? " (ExecuteCommandLists saw no game DIRECT queue on any thread)" : "");
            MarkBad(sc);
            return;
        }
        NoteBuild(g_ctxChurn, now);
    }
    if (!g_ctx.ok) return;
    // the same address can be a NEW swapchain (old one released, e.g. frame generation toggled): its queue tells.
    // A fallback queue is re-checked, except [Debug] OsdAnyThreadQueue = 1 (the old never-re-checked behaviour).
    // The FSR presenter drops a queue that belongs to another thread instead of drawing on it.
    ID3D12CommandQueue* q = g_ctx.q;
    if (!g_ctx.qFallback) {
        q = nullptr;
        if (FAILED(sc->GetDevice(IID_PPV_ARGS(&q))) || !q) return;
        q->Release();
    } else if (!g_anyThreadQueue && (t_isFsr || t_foreign) && !ThreadDirectQ()) {
        // Leave the game thread's context in place. Tearing it down here thrashes the only overlay
        // context, and drawing this present would submit on the game queue from the FSR thread.
        static bool logged = false;
        if (!logged) {
            logged = true;
            OLOG("%s presenter has no own DIRECT queue yet - not drawing on the game queue", t_isFsr ? "FSR" : "frame-generation");
        }
        return;
    } else if (!g_anyThreadQueue && ThreadDirectQ()) {
        q = ThreadDirectQ();
    }
    if (q != g_ctx.q) {
        OLOG("swapchain %p now presents on another queue (%p -> %p) - rebuilding", (void*)sc, (void*)g_ctx.q, (void*)q);
        DestroyCtx(g_ctx);
        g_st = Stats{};
        const bool churn = Churning(g_ctxChurn, now);
        if (churn) OLOG("swapchain queue changed %d times in %.0f s - overlay off for this swapchain", kChurnBuilds, kChurnSecs);
        if (!churn) NoteBuild(g_ctxChurn, now);
        if (churn || !BuildCtx(g_ctx, sc)) {
            DestroyCtx(g_ctx);
            MarkBad(sc);
            return;
        }
    }
    g_ctx.lastPresent = now;
    padlat::OnPresent(g_ctx.q, now);  // 1.7.35 PadLatency: present stamp + GPU-done fence (no-op when off)
    gpuopt::OnFrame();  // once per frame of the drawing (game) swapchain
    gimerge::OnFrame(); // 1.7.29 GIProbe / GIMerge frame counter
    tilestats::OnFrame();
    dsubcount::OnFrame();   // #169579 DSC frame clock (no-op unless [Profiler] DrawSubmitCount = 1)
    samelook::OnPresent();  // 1.7.49 VSMA: calls per frame in the stats line
    livectl::OnFrame();     // 1.7.53 fast testing: the A/B windows' frame clock (no-op unless [Debug] LiveCtl = 1)
    gp::OnFrame();      // GP profiler: reads the timestamps of 6 frames ago
    fgstamp::OnFrame(); // #168566 FGS FgStamp = 3: per-frame call ordinal of the stamped submit site
    if (!g_firstDraw) g_firstDraw = now;  // popup clock starts at the first hooked game frame
    UpdateStats(now);
    menu::OnPresent();  // menu input + runtime switches (needs a working drawing context, checked above)
    if (t_inProxyCall) {  // #172664: the proxy present owns this real frame's tick; the bottom presents only count
        t_proxyTicked = 1;
        g_proxyTickAt = now;
    }
    static bool loggedFirst = false;
    // [Latency] FrameWarp: Mode B (FG-on presentCallback install + safe game-queue HUD-less/UI-mask copy ring)
    // on proxy Present BEFORE original proxy Present; Mode A (FG-off late camera warp) before DrawFrame.
    if (fwarp::NeedsProxyTick()) {
        if (t_inProxyCall && g_ctx.dev) {
            ID3D12CommandQueue* pq = ProxyQueueFor(g_ctx.dev);
            fwarp::OnProxyPresent(g_ctx.dev, pq, now);
            if (pq) pq->Release();
        } else if (!t_inProxyCall && !t_isFsr && !t_foreign) {
            fwarp::OnBottomPresent();
            if (fwarp::On() && g_ctx.sc3) fwarp::Apply(g_ctx.dev, g_ctx.q, g_ctx.sc3, now);
        }
    }
    // #173519: while the FG presenter draws the overlay on every displayed frame (real + generated), the proxy present
    // only ticks; drawing here too would put the overlay into the real frames twice (and only there).
    if (!(t_inProxyCall && FgDrawLive(now)) && DrawFrame(g_ctx, now)) {
        cover->id=menu::CoverDrawn((uint64_t)sc,g_coverContextGeneration.load());
        cover->submitted=cover_present::Valid(cover->id);
        if (!loggedFirst) {
            loggedFirst = true;
            OLOG("first overlay frame drawn (%d quads)", g_n);
        }
        ++g_st.draws;
    }
}

// GitHub #97: the fault line named no address, so a GPU removal (0x887A0005 in the game's fatal box 18 ms later) could not be
// told apart from an overlay bug. The filter copies where it faulted; the handler logs module+offset, the access and the
// device's removal reason (short lines: the crash upload keeps 120 chars per log line).
struct OsdFault {
    void* at;
    ULONG_PTR kind, addr;
    DWORD n;
};
OsdFault g_osdFault{};
int OsdFaultFilter(EXCEPTION_POINTERS* ep) {
    g_osdFault.at = ep->ExceptionRecord->ExceptionAddress;
    g_osdFault.n = ep->ExceptionRecord->NumberParameters;
    g_osdFault.kind = g_osdFault.n >= 1 ? ep->ExceptionRecord->ExceptionInformation[0] : 0;
    g_osdFault.addr = g_osdFault.n >= 2 ? ep->ExceptionRecord->ExceptionInformation[1] : 0;
    return EXCEPTION_EXECUTE_HANDLER;
}
void LogOsdFault(DWORD code) {
    if (!g_log) return;
    char mod[MAX_PATH] = "?";
    HMODULE hm = nullptr;
    uintptr_t off = (uintptr_t)g_osdFault.at;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (const char*)g_osdFault.at, &hm) && hm) {
        char full[MAX_PATH];
        if (GetModuleFileNameA(hm, full, MAX_PATH)) {
            const char* b = strrchr(full, '\\');
            snprintf(mod, sizeof mod, "%s", b ? b + 1 : full);
        }
        off -= (uintptr_t)hm;
    }
    g_log("OSD: exception %08lX while drawing - overlay disabled for this session", code);
    g_log("OSD: fault at %s+0x%llx %s 0x%llx", mod, (unsigned long long)off,
          g_osdFault.n < 2 ? "-" : g_osdFault.kind == 0 ? "read" : g_osdFault.kind == 1 ? "write" : "exec",
          (unsigned long long)g_osdFault.addr);
    char dr[256];
    devremoved::Describe(dr, sizeof dr);
    for (char* p = dr; *p; ++p)
        if (*p == '\r' || *p == '\n') *p = ' ';
    g_log("OSD: gpu %.100s", dr);
}

void OnPresentSafe(IDXGISwapChain* sc, cover_present::Ticket* cover) {
    __try {
        OnPresent(sc,cover);
    } __except (OsdFaultFilter(GetExceptionInformation())) {
        const DWORD code = GetExceptionCode();
        dxgidiag::Note(dxgidiag::Present, dxgidiag::Fault, sc, nullptr, S_OK, false, code);
        InterlockedExchange(&g_disabled, 1);
        __try {
            LogOsdFault(code);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
}

// #173519: the overlay on the frame-generation presenter's own swapchain + queue (real and generated frames alike). The tick
// (menu input, PauseDetect, BuildOverlay state) stays on the proxy present; this only draws the current state.
// Streamline's sl.interposer wraps the frame-generation presenter's real swapchain; its proxy GetDevice gives no queue
// (E_NOINTERFACE). QueryInterface with Streamline's StreamlineRetrieveBaseInterface IID returns the native DXGI swapchain,
// whose GetDevice(ID3D12CommandQueue) is the queue the presenter presents on.
const GUID kSlBaseIid = {0xADEC44E2, 0x61F0, 0x45C3, {0xAD, 0x9F, 0x1B, 0x37, 0x37, 0x92, 0x84, 0xFF}};
IDXGISwapChain* g_fgKey = nullptr;  // the swapchain the presenter calls Present on (proxy); g_fgCtx.sc may be the native one
// native swapchain with its own present queue (raw pointer: the proxy keeps it alive), or nullptr
IDXGISwapChain* NativeWithQueue(IDXGISwapChain* sc, HRESULT* qiHr, HRESULT* devHr) {
    IDXGISwapChain* cand[2] = {sc, nullptr};
    IUnknown* base = nullptr;
    *qiHr = sc->QueryInterface(kSlBaseIid, (void**)&base);
    if (SUCCEEDED(*qiHr) && base) {
        IDXGISwapChain* nat = nullptr;
        if (SUCCEEDED(base->QueryInterface(IID_PPV_ARGS(&nat))) && nat) {
            cand[1] = nat;
            nat->Release();
        }
        base->Release();
    }
    for (IDXGISwapChain* c : cand) {
        if (!c) continue;
        ID3D12CommandQueue* q = nullptr;
        *devHr = c->GetDevice(IID_PPV_ARGS(&q));
        if (SUCCEEDED(*devHr) && q) {
            const bool direct = q->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT;
            q->Release();
            if (direct) return c;
        }
    }
    return nullptr;
}
// The presenter thread's present queue when the swapchain cannot name it: the DIRECT queue this thread last submitted
// on, else the DIRECT queue it last made Wait (FSR's presenter waits on its present queue for the interpolated frame
// right before Present, even when it submits no command lists itself). Both are ordered with this thread's Present.
ID3D12CommandQueue* PresenterThreadQueue() {
    if (ID3D12CommandQueue* own = ThreadDirectQ()) return own;
    static thread_local ID3D12CommandQueue* checked = nullptr;
    static thread_local bool checkedDirect = false;
    static thread_local LONG checkedEpoch = 0;  // a freed queue's address can come back as another type after a change
    const LONG qe = QEpoch();
    ID3D12CommandQueue* w = t_lastWaitEpoch == qe ? t_lastWaitQ : nullptr;  // GH #215: none from before a change
    if (!w) return nullptr;
    if (w != checked || checkedEpoch != qe) {
        checked = w;
        checkedEpoch = qe;
        checkedDirect = w->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT;
    }
    return checkedDirect ? w : nullptr;
}
ID3D12CommandQueue* g_fgThreadQ = nullptr;  // the presenter-thread queue g_fgCtx was built on (nullptr: swapchain's own)
void FgPresenterDraw(IDXGISwapChain* sc, int64_t now) {
    if (g_fgCtxDead || !g_ctx.ok) return;
    ID3D12CommandQueue* const thrQ = PresenterThreadQueue();
    if (g_fgCtx.ok && g_fgKey == sc && g_fgThreadQ && thrQ && thrQ != g_fgThreadQ) {
        OLOG("FG presenter overlay: presenter queue %p -> %p - rebuilding", (void*)g_fgThreadQ, (void*)thrQ);
        g_fgCtx.ok = false;
    }
    if (g_fgKey != sc || !g_fgCtx.ok) {
        if (g_fgCtx.sc) {
            DestroyCtx(g_fgCtx);
            if (g_ctx.dev) devremoved::NoteDevice(g_ctx.dev);  // DestroyCtx forgot the shared device
        }
        g_fgKey = sc;
        g_fgDrawAt = 0;
        g_fgThreadQ = nullptr;
        HRESULT qiHr = E_FAIL, devHr = E_FAIL;
        IDXGISwapChain* nat = NativeWithQueue(sc, &qiHr, &devHr);
        IDXGISwapChain* target = nat ? nat : sc;
        if (!nat && !thrQ) {
            // the first presents after a frame-generation (re)start come before any queue call; counted per start
            static LONG fgWaitSubmits = 0;  // same rule as OnPresent: presents without game work do not count
            const LONG gs = g_gameSubmits;
            const bool counted = gs != fgWaitSubmits;
            fgWaitSubmits = gs;
            if (!counted || ++g_fgQueueWaits < 600) {
                g_fgKey = nullptr;
                return;
            }
        }
        if ((!nat && !thrQ) || IsBad(sc) || Churning(g_fgChurn, now)) {
            OLOG("FG presenter overlay: swapchain %p (%s) %s (Streamline base QI %08lX, GetDevice %08lX) - drawing on real "
                 "frames only", (void*)sc, ModuleOf(*(void**)sc).c_str(),
                 (nat || thrQ) ? "rebuilt too often" : "has no DIRECT present queue we can see", (unsigned long)qiHr,
                 (unsigned long)devHr);
            g_fgCtxDead = true;
            return;
        }
        NoteBuild(g_fgChurn, now);
        const bool needQ = g_needQueue;
        const int builds = g_ctxBuilds;
        const int qWaits = g_queueWaits;
        const bool qWaitLogged = g_queueWaitLogged;
        ID3D12CommandQueue* const savedDirect = t_lastDirectQ;
        const LONG savedEpoch = t_lastDirectEpoch;
        if (!nat) {  // BuildCtx's queue capture takes this thread's queue (device-checked there)
            t_lastDirectQ = thrQ;
            t_lastDirectEpoch = QEpoch();  // thrQ is current (PresenterThreadQueue checked the epoch)
        }
        const bool ok = BuildCtx(g_fgCtx, target);
        t_lastDirectQ = savedDirect;
        t_lastDirectEpoch = savedEpoch;
        g_needQueue = needQ;
        g_ctxBuilds = builds;
        g_queueWaits = qWaits;
        g_queueWaitLogged = qWaitLogged;
        if (!ok || (g_fgCtx.qFallback && g_fgCtx.q != thrQ)) {
            OLOG("FG presenter overlay: context on swapchain %p failed - drawing on real frames only", (void*)target);
            DestroyCtx(g_fgCtx);
            if (g_ctx.dev) devremoved::NoteDevice(g_ctx.dev);
            g_fgCtxDead = true;
            return;
        }
        g_fgQueueWaits = 0;  // built: the next frame-generation start gets its own wait budget
        if (g_fgCtx.qFallback) g_fgThreadQ = thrQ;
        OLOG("FG presenter overlay: drawing on swapchain %p (%s), present queue %p from %s (every displayed frame, #173519)",
             (void*)sc, nat ? (nat == sc ? "own" : "Streamline base") : "proxy", (void*)g_fgCtx.q,
             g_fgThreadQ ? (g_fgThreadQ == savedDirect ? "presenter submit" : "presenter Wait") : "swapchain");
    }
    if (DrawFrame(g_fgCtx, now)) {
        g_fgDrawAt = now;
        InterlockedIncrement64(&g_fgDrawnN);
    } else {
        InterlockedIncrement64(&g_fgMissDraw);
    }
}
void FgPresenterDrawSafe(IDXGISwapChain* sc, int64_t now) {
    InterlockedIncrement64(&g_fgPresN);
    const LONG64 before = g_fgDrawnN + g_fgMissDraw;
    __try {
        FgPresenterDraw(sc, now);
        if (g_fgDrawnN + g_fgMissDraw == before) InterlockedIncrement64(&g_fgMissCtx);
    } __except (OsdFaultFilter(GetExceptionInformation())) {
        const DWORD code = GetExceptionCode();
        InterlockedExchange(&g_disabled, 1);
        __try {
            LogOsdFault(code);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
}

// #172664: the proxy present ticks this frame, or ticked recently and this is the FSR / frame-generation presenter thread
bool ProxyOwnsFrame(int64_t now) {
    if (t_inProxy) return t_proxyTicked != 0;
    const LONG64 at = g_proxyTickAt;
    return (t_isFsr || t_foreign) && at && Secs(now - at) < 0.5;
}

// #292: hitchlog feed dedupe per presenting thread (hitchfeed_calc.h): proxy and bottom presents of one frame count once
thread_local hitchfeed::State t_hitchFeed;

void Hooked(IDXGISwapChain* sc, UINT flags, cover_present::Ticket* cover) {
    cover->outermost=t_depth==1;cover->testPresent=(flags & DXGI_PRESENT_TEST)!=0;
    if (t_depth != 1 || (flags & DXGI_PRESENT_TEST) || g_disabled) return;
    const int64_t now = Qpc();
    CountPresent(sc, now);  // every swapchain, every presenting thread (FG presenter included), lock-free
    NotePresentThread(now);
    // [Debug] HitchLog: game-thread frame gap line (lock-free of the overlay). #292: a present nested in the FG proxy's Present
    // was already fed there (HkProxyPresent), and a bottom present right after this thread's proxy present is that frame again.
    if (!t_isFsr && !t_inProxy && hitchfeed::Take(t_hitchFeed, hitchfeed::kBottom, now, g_freq.QuadPart)) hitchlog::OnGamePresent(now);
    // #97638 report perf snapshot: one ring store per frame, a sample every 250 ms. GH #228 / pc #192103: a present nested in the FG
    // proxy's Present was already counted there (HkProxyPresent), so it is skipped here (no double frame).
    if (!t_isFsr && !t_inProxy) perfsnap::OnGamePresent(now);
    if (!TryAcquireSRWLockExclusive(&g_lock)) {
        // #174105: the FG presenter must draw every displayed frame. The lock is held only by the game thread's proxy tick
        // (ProxyHooked: OnPresent with no presenter dependency, well under a millisecond), so the presenter waits for it;
        // returning here ("just present") put a frame without the overlay on screen each time the two overlapped (the
        // light periodic flicker after v5). Other threads still skip.
        if (t_inProxy || !(t_isFsr || t_foreign) || !ProxyOwnsFrame(now)) return;  // another thread is drawing: just present
        AcquireSRWLockExclusive(&g_lock);
        const LONG64 us = (LONG64)((Qpc() - now) * 1000000 / g_freq.QuadPart);
        InterlockedIncrement64(&g_fgLockWaits);
        InterlockedAdd64(&g_fgLockWaitUs, us);
        for (LONG64 m = g_fgLockWaitMaxUs; us > m; m = g_fgLockWaitMaxUs)
            if (InterlockedCompareExchange64(&g_fgLockWaitMaxUs, us, m) == m) break;
    }
    __try {
        ApplyLatency(sc, now);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (t_isFsr || t_foreign) {
        // #172664: while frame generation runs, the game thread's presents stop reaching this hook, so UpdateStats (which
        // probes the proxy for #154769) never runs; probe from the presenter (cheap reads, a vtable patch once).
        static int64_t lastProbe = 0;
        if (!g_proxyVt && Secs(now - lastProbe) >= 0.25) {
            lastProbe = now;
            ProbeProxy();
        }
    }
    if (!ProxyOwnsFrame(now)) OnPresentSafe(sc, cover);
    else if (!t_inProxy && (t_isFsr || t_foreign)) FgPresenterDrawSafe(sc, now);  // #173519 every displayed frame
    ReleaseSRWLockExclusive(&g_lock);
}

// #172664: the overlay frame on the FG proxy's present (game thread, real frames, the game's own DIRECT queue).
void ProxyHooked(IDXGISwapChain* sc, cover_present::Ticket* cover) {
    cover->outermost = true;
    cover->testPresent = false;
    t_proxyTicked = 0;
    if (t_depth != 0 || g_disabled) return;
    if (!TryAcquireSRWLockExclusive(&g_lock)) return;  // another thread is drawing: the nested bottom present may tick
    t_inProxyCall = 1;
    OnPresentSafe(sc, cover);
    t_inProxyCall = 0;
    ReleaseSRWLockExclusive(&g_lock);
}

HRESULT STDMETHODCALLTYPE HkProxyPresent(IDXGISwapChain* sc, UINT sync, UINT flags) {
    if (flags & DXGI_PRESENT_TEST) return g_origProxyPresent(sc, sync, flags);
    InterlockedIncrement64(&g_nProxy);
    if (t_inProxy) return g_origProxyPresent(sc, sync, flags);  // re-entered: the outer call owns this frame
    // GH #228 / pc #192103: while FG runs the game thread hands its real frames to this proxy and presents 0/s to the bottom
    // chain (only the FSR presenter thread does), so perfsnap's frame ring and menu-open freeze went stale for whole sessions.
    // The proxy's outer call on a non-presenter thread is the rendered frame: count it here (Hooked skips the nested one).
    if (!t_isFsr && t_depth == 0) {
        const int64_t now = Qpc();
        perfsnap::OnGamePresent(now);
        // #292: hitchlog too - with FSR FG the game thread presents 0/s to the bottom chain, so hitchlog's previous game present
        // went stale for whole stretches and the next bottom present logged them as one "freeze" (103 freezes, 9480 s of 11336)
        if (hitchfeed::Take(t_hitchFeed, hitchfeed::kProxy, now, g_freq.QuadPart)) hitchlog::OnGamePresent(now);
    }
    cover_present::Ticket cover{};
    ProxyHooked(sc, &cover);
    t_inProxy = 1;
    t_proxyWaitSeen = 0;
    const HRESULT hr = g_origProxyPresent(sc, sync, flags);
    t_inProxy = 0;
    t_proxyTicked = 0;
    menu::CoverPresented(cover, g_coverContextGeneration.load(), hr);
    return hr;
}

// 1.7.44 present filters (2.0.28: FramePacing's present mode log + [Latency] VrrPresent, through the Present tool): outermost call only, never DXGI_PRESENT_TEST. Thread role from
// NotePresentThread (1 = FidelityFX presenter, 0 = other, -1 = not looked at yet).
bool PresentArgs(IDXGISwapChain* sc, UINT& sync, UINT& flags, const void* caller) {
    if (t_depth != 1 || (flags & DXGI_PRESENT_TEST)) return false;
    return presite::Filter(sc, sync, flags, caller, t_named ? t_isFsr : -1);
}

HRESULT STDMETHODCALLTYPE HkPresent(IDXGISwapChain* sc, UINT sync, UINT flags) {
    ++t_depth;
    if (t_depth >= kPresentLoopDepth) {  // #38 hook loop: skip every hook, present once on DXGI
        if (loopbrk::Decide(t_depth, kPresentLoopDepth) == loopbrk::Step::Skip) {  // #138: DXGI itself loops back
            if (!InterlockedExchange(&g_presentSkipLogged, 1))
                OLOG("Present still looping after the direct DXGI call (DXGI is patched by another overlay) - nested call dropped");
            --t_depth;
            return S_OK;
        }
        if (!InterlockedExchange(&g_presentLoopLogged, 1))
            OLOG("Present re-entered %d deep on one thread (another overlay's hook loops through ours via %s) - calling DXGI directly%s",
                 t_depth, ModuleOf((const void*)g_origPresent).c_str(), g_realPresent ? "" : " (DXGI address unknown: frame skipped)");
        const HRESULT hr = g_realPresent ? g_realPresent(sc, sync, flags) : S_OK;
        --t_depth;
        return hr;
    }
    auto diag = dxgidiag::Begin(sc, dxgidiag::Present, sync, flags, t_depth,
                              reinterpret_cast<const void*>(g_origPresent), _ReturnAddress());
    const bool passthrough = dxgidiag::Passthrough();
    dxgidiag::Mark(diag, dxgidiag::Overlay, sync, flags);
    cover_present::Ticket cover{};
    if (!passthrough) Hooked(sc, flags, &cover);
    UINT s2 = sync, f2 = flags;
    dxgidiag::Mark(diag, dxgidiag::Filter, sync, flags);
    const bool rw = !passthrough && PresentArgs(sc, s2, f2, _ReturnAddress());
    const HRESULT hr = dxgidiag::Forward(sync, flags, s2, f2, rw,
        [&](UINT si, UINT pf) { return g_origPresent(sc, si, pf); },
        [&](dxgidiag::Stage stage, UINT si, UINT pf, int32_t result) {
            if (stage == dxgidiag::Returned) dxgidiag::Result(diag, result, sc);
            else dxgidiag::Mark(diag, stage, si, pf);
        },
        [&](int32_t result) { presite::Refused(sc, result); });
    menu::CoverPresented(cover, g_coverContextGeneration.load(), hr);
    dxgidiag::End(diag);
    --t_depth;
    return hr;
}

HRESULT STDMETHODCALLTYPE HkPresent1(IDXGISwapChain1* sc, UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS* p) {
    ++t_depth;
    if (t_depth >= kPresentLoopDepth) {  // #38 hook loop, see HkPresent
        if (loopbrk::Decide(t_depth, kPresentLoopDepth) == loopbrk::Step::Skip) {  // #138, see HkPresent
            if (!InterlockedExchange(&g_presentSkipLogged, 1))
                OLOG("Present1 still looping after the direct DXGI call (DXGI is patched by another overlay) - nested call dropped");
            --t_depth;
            return S_OK;
        }
        if (!InterlockedExchange(&g_presentLoopLogged, 1))
            OLOG("Present1 re-entered %d deep on one thread (another overlay's hook loops through ours via %s) - calling DXGI directly%s",
                 t_depth, ModuleOf((const void*)g_origPresent1).c_str(), g_realPresent1 ? "" : " (DXGI address unknown: frame skipped)");
        const HRESULT hr = g_realPresent1 ? g_realPresent1(sc, sync, flags, p) : S_OK;
        --t_depth;
        return hr;
    }
    auto diag = dxgidiag::Begin(sc, dxgidiag::Present1, sync, flags, t_depth,
                              reinterpret_cast<const void*>(g_origPresent1), _ReturnAddress(), p);
    const bool passthrough = dxgidiag::Passthrough();
    dxgidiag::Mark(diag, dxgidiag::Overlay, sync, flags);
    cover_present::Ticket cover{};
    if (!passthrough) Hooked(sc, flags, &cover);
    UINT s2 = sync, f2 = flags;
    dxgidiag::Mark(diag, dxgidiag::Filter, sync, flags);
    const bool rw = !passthrough && PresentArgs(sc, s2, f2, _ReturnAddress());
    const HRESULT hr = dxgidiag::Forward(sync, flags, s2, f2, rw,
        [&](UINT si, UINT pf) { return g_origPresent1(sc, si, pf, p); },
        [&](dxgidiag::Stage stage, UINT si, UINT pf, int32_t result) {
            if (stage == dxgidiag::Returned) dxgidiag::Result(diag, result, sc);
            else dxgidiag::Mark(diag, stage, si, pf);
        },
        [&](int32_t result) { presite::Refused(sc, result); });
    menu::CoverPresented(cover, g_coverContextGeneration.load(), hr);
    dxgidiag::End(diag);
    --t_depth;
    return hr;
}

HRESULT STDMETHODCALLTYPE HkSetColorSpace1(IDXGISwapChain3* sc, DXGI_COLOR_SPACE_TYPE cs) {
    // GitHub #100: another overlay (a version.dll proxy) re-hooked SetColorSpace1 around ours and called back through the
    // vtable, so the two hooks recursed until the stack overflowed 6 s after start. Same breaker as Present (#38).
    // GitHub #138: with the Steam overlay that DXGI function is detoured back into the loop, so the depth now also counts
    // the direct call and anything nested below it is dropped (loop_breaker.h).
    struct DepthGuard { DepthGuard() { ++t_csDepth; } ~DepthGuard() { --t_csDepth; } } depthGuard;
    const loopbrk::Step step = loopbrk::Decide(t_csDepth, kPresentLoopDepth);
    if (step == loopbrk::Step::Skip) {
        if (!InterlockedExchange(&g_csSkipLogged, 1))
            OLOG("SetColorSpace1 still looping after the direct DXGI call (DXGI is patched by another overlay via %s) - nested call dropped",
                 ModuleOf((const void*)g_realSetCs1).c_str());
        return S_OK;
    }
    if (step == loopbrk::Step::Direct) {
        if (!InterlockedExchange(&g_csLoopLogged, 1))
            OLOG("SetColorSpace1 re-entered %d deep on one thread (another overlay's hook loops through ours via %s) - calling DXGI directly%s",
                 t_csDepth, ModuleOf((const void*)g_origSetCs1).c_str(), g_realSetCs1 ? "" : " (DXGI address unknown: call skipped)");
        return g_realSetCs1 ? g_realSetCs1(sc, cs) : S_OK;
    }
    dxgidiag::Note(dxgidiag::ColorSpace, dxgidiag::Enter, sc, reinterpret_cast<void*>(g_origSetCs1), S_OK, false, cs);
    HRESULT hr = g_origSetCs1(sc, cs);
    dxgidiag::Note(dxgidiag::ColorSpace, dxgidiag::Returned, sc, reinterpret_cast<void*>(g_origSetCs1), hr, true, cs);
    if (SUCCEEDED(hr)) {
        if (g_colorSpace != (LONG)cs) OLOG("swapchain %p color space -> %d", (void*)sc, (int)cs);
        InterlockedExchange(&g_colorSpace, (LONG)cs);
    }
    return hr;
}
