// present_queue.h - the hooks on ID3D12CommandQueue (part of present.c): ExecuteCommandLists hands every submission to the submit
// clients and remembers the game's DIRECT queues for swapchains that name none; Wait finds the queue a frame-generation proxy orders
// its frames with.
//
// Some swapchain proxies (Streamline's sl.interposer under Proton) refuse GetDevice(ID3D12CommandQueue). Then the presenting queue is
// the last DIRECT queue the game submitted on, on this thread or else on any. Raw pointers, no references: the site AddRefs the one it
// picks right after it submitted. GitHub #215/#216: a capture older than a swapchain change can name a queue of the old chain's setup;
// with FSR switched off that retired queue removed the device 50 ms later. So every capture carries the epoch, a swapchain change
// starts a new one, and only queues used after the change count. The game submits every frame: the wait is a frame or two.
#pragma once

typedef void(STDMETHODCALLTYPE* PrEclFnQ)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);
typedef HRESULT(STDMETHODCALLTYPE* PrWaitFn)(ID3D12CommandQueue*, ID3D12Fence*, UINT64);
#define SLOT_ECL 10
#define SLOT_QUEUE_WAIT 15
static PrEclFnQ g_origEcl;
static PrWaitFn g_origWait;
static void** g_eclSlot;
static volatile LONG g_epoch = 1;
static volatile LONG g_gameSubmits;           // lost counts under a race do no harm
static ID3D12CommandQueue* volatile g_anyQ;   // any game thread's last DIRECT queue
static volatile LONG g_anyEpoch;
typedef struct {
    ID3D12CommandQueue *last, *own, *wait, *checked;  // last submitted on; ... DIRECT; made wait; wait queue whose type is known
    LONG last_epoch, own_epoch, wait_epoch, checked_epoch;
    int32_t last_direct, checked_direct;
    int32_t depth;         // Present nesting
    int32_t in_proxy;      // inside a proxy's Present
    int32_t proxy_call;    // the stages run for a proxy's Present
    int32_t proxy_ticked;  // ... and did run
    int32_t proxy_undrawn; // ... without DRAW: the presenter draws
    int32_t proxy_waited;  // the first Wait in it was seen
    int32_t told;          // the thread was logged
} PrSiteTls;
static __declspec(thread) PrSiteTls t_site;

static int32_t QueueIsDirect(ID3D12CommandQueue* q) {  // the C binding of GetDesc has the wrong shape: MSVC returns structs by pointer
    typedef D3D12_COMMAND_QUEUE_DESC*(STDMETHODCALLTYPE * DescFn)(ID3D12CommandQueue*, D3D12_COMMAND_QUEUE_DESC*);
    D3D12_COMMAND_QUEUE_DESC d;
    return ((DescFn)(*(void***)q)[18])(q, &d)->Type == D3D12_COMMAND_LIST_TYPE_DIRECT;
}
static ID3D12CommandQueue* OwnQueue(void) { return t_site.own_epoch == g_epoch ? t_site.own : NULL; }
// The queue this presenter thread presents on when its swapchain does not say: the one it submitted on, else the one it made wait
// (FSR's presenter waits on its present queue for the interpolated frame right before Present). Both are ordered with its Present.
static ID3D12CommandQueue* PresenterQueue(void) {
    PrSiteTls* const t = &t_site;
    const LONG e = g_epoch;
    if (t->own && t->own_epoch == e) return t->own;
    if (!t->wait || t->wait_epoch != e) return NULL;
    if (t->wait != t->checked || t->checked_epoch != e) {
        t->checked = t->wait;
        t->checked_epoch = e;
        t->checked_direct = QueueIsDirect(t->wait);
    }
    return t->checked_direct ? t->wait : NULL;
}

// ---- who submits: only the game itself or Streamline's interposer counts ----
// The queues that FSR's library and other middleware make are DIRECT too, but die with their swapchain (a crash 2 s after frame
// generation was switched off under Proton).
static PrRange g_exe, g_sl;
static HMODULE ModuleAt(const void* p) {
    HMODULE m = NULL;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)p, &m);
    return m;
}
static __forceinline int32_t InRange(uintptr_t a, const PrRange* r) { return a >= r->lo && a < r->hi; }
static int32_t InGame(uintptr_t a) {
    static volatile LONG tries;
    if (!g_exe.hi) g_exe = ImageRange(GetModuleHandleW(NULL));
    if (!g_sl.hi && (InterlockedIncrement(&tries) & 63) == 1) g_sl = ImageRange(GetModuleHandleW(L"sl.interposer.dll"));  // may load late
    return InRange(a, &g_exe) || InRange(a, &g_sl);
}
// GitHub #215: a capture tool's hook can sit in front of this one (Medal re-hooks after every new swapchain), then the call comes from
// its DLL. The next frames up are looked at: the hook's own module, then the game's own ExecuteCommandLists call.
static __declspec(noinline) int32_t CallerIsGame(const void* ra) {
    void* fr[8];
    USHORT got, i = 0;
    if (InGame((uintptr_t)ra)) return 1;
    got = RtlCaptureStackBackTrace(0, 8, fr, NULL);
    while (i < got && fr[i] != ra) ++i;
    for (USHORT j = i + 1; j < got && j <= i + 2; ++j) {
        const uintptr_t up = (uintptr_t)fr[j];
        if (InRange(up, &g_sl)) return 1;
        if (InRange(up, &g_exe)) return up - 7 >= g_exe.lo && PrIsEclCall((const uint8_t*)up);
        if (!ModuleAt(ra) || ModuleAt(fr[j]) != ModuleAt(ra)) return 0;
    }
    return 0;
}

// ---- census: who calls ExecuteCommandLists, for 3 s after the install and after each swapchain change (log only, #215) ----
#define CENSUS_ROWS 12
static struct { HMODULE mod; const void* ra; LONG calls, game, direct; ID3D12CommandQueue* q; int32_t is_direct; DWORD tid; } g_cen[CENSUS_ROWS];
static int32_t g_cenN, g_cenDumps;
static LONG g_cenOther;
static SRWLOCK g_cenLock = SRWLOCK_INIT;
static volatile LONG g_cenOn;
static int64_t g_cenUntil;
static const char* g_cenWhy = "";
static void CensusNote(const void* ra, ID3D12CommandQueue* q, int32_t game) {
    const HMODULE m = ModuleAt(ra);
    int32_t i = 0;
    AcquireSRWLockExclusive(&g_cenLock);
    while (i < g_cenN && (g_cen[i].mod != m || (!m && g_cen[i].ra != ra))) ++i;
    if (i < CENSUS_ROWS) {
        if (i == g_cenN) {
            memset(&g_cen[i], 0, sizeof g_cen[i]);
            g_cen[i].mod = m;
            ++g_cenN;
        }
        if (q != g_cen[i].q) {
            g_cen[i].q = q;
            g_cen[i].is_direct = QueueIsDirect(q);
        }
        ++g_cen[i].calls;
        g_cen[i].game += game;
        g_cen[i].direct += g_cen[i].is_direct;
        g_cen[i].ra = ra;
        g_cen[i].tid = GetCurrentThreadId();
    } else ++g_cenOther;
    ReleaseSRWLockExclusive(&g_cenLock);
}
static void CensusStart(const char* why) {
    if (g_cenDumps >= 12) return;  // a session with many switches logs the first 12 only
    AcquireSRWLockExclusive(&g_cenLock);
    g_cenN = 0;
    g_cenOther = 0;
    g_cenWhy = why;
    g_cenUntil = Qpc() + 3 * g_freq;
    ReleaseSRWLockExclusive(&g_cenLock);
    InterlockedExchange(&g_cenOn, 1);
}
static void STDMETHODCALLTYPE HkEcl(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* lists);
static void CensusDump(int64_t now) {
    if (!g_cenOn || now < g_cenUntil) return;
    InterlockedExchange(&g_cenOn, 0);
    ++g_cenDumps;
    AcquireSRWLockExclusive(&g_cenLock);
    SLOG("PRESENT: submissions, 3 s %s: %d caller module(s), %ld more calls; queue slot 10 = %s; game submits so far %ld, epoch %ld, last game DIRECT "
         "queue %p (epoch %ld)", g_cenWhy, g_cenN, (long)g_cenOther, !g_eclSlot ? "-" : *g_eclSlot == (void*)HkEcl ? "our hook" : WHERE(*g_eclSlot),
         (long)g_gameSubmits, (long)g_epoch, (void*)g_anyQ, (long)g_anyEpoch);
    for (int32_t i = 0; i < g_cenN; ++i)
        SLOG("PRESENT:   from %s: %ld calls (%ld the game's, %ld on DIRECT), last queue %p, thread %lu", WHERE(g_cen[i].ra), (long)g_cen[i].calls,
             (long)g_cen[i].game, (long)g_cen[i].direct, (void*)g_cen[i].q, (unsigned long)g_cen[i].tid);
    ReleaseSRWLockExclusive(&g_cenLock);
}

static void STDMETHODCALLTYPE HkEcl(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* lists) {
    const void* const ra = _ReturnAddress();
    const int32_t game = CallerIsGame(ra);
    if (g_cenOn) CensusNote(ra, q, game);
    if (game) {
        PrSiteTls* const t = &t_site;
        const LONG e = g_epoch;
        g_gameSubmits = g_gameSubmits + 1;
        if (q != t->last || e != t->last_epoch) {  // asked only when the queue changes, or after a swapchain change: a freed queue's
            t->last = q;                           // address can come back as another type
            t->last_epoch = e;
            t->last_direct = QueueIsDirect(q);
        }
        if (t->last_direct) {
            t->own = q;
            t->own_epoch = e;
            g_anyQ = q;
            if (g_anyEpoch != e) InterlockedExchange(&g_anyEpoch, e);  // after the queue: a reader checks the epoch first
        }
    }
    PrQueueSubmit(q, n, (void* const*)lists, ra, game ? N3PR_SF_GAME : 0, (N3PrEclFn)g_origEcl);
}

// ---- the proxy's queue ----
// FidelityFX's proxy makes the game's queue wait for the presenter (its first queue call in Present) and signals it when the frame is
// handed over; the presenter copies the back buffer after that signal. Drawing submitted on another queue is not ordered with that copy
// and never reached the screen. So the first Wait inside the proxy's Present names the queue for drawing, from the next frame on.
static SRWLOCK g_proxyQLock = SRWLOCK_INIT;
static ID3D12CommandQueue* g_proxyQ;  // referenced
static void NoteProxyQueue(ID3D12CommandQueue* q) {
    ID3D12CommandQueue* old;
    AcquireSRWLockExclusive(&g_proxyQLock);
    old = g_proxyQ;
    if (old != q) {
        q->lpVtbl->AddRef(q);
        g_proxyQ = q;
    }
    ReleaseSRWLockExclusive(&g_proxyQLock);
    if (old == q) return;
    if (old) old->lpVtbl->Release(old);
    SLOG("PRESENT: the frame-generation proxy orders its frames with queue %p (%s): drawing in its Present goes there", (void*)q, WHERE(*(void**)q));
}
static ID3D12CommandQueue* ProxyQueueFor(ID3D12Device* dev) {  // referenced, or NULL
    static int32_t logged;
    ID3D12CommandQueue* q;
    ID3D12Device* d = NULL;
    AcquireSRWLockShared(&g_proxyQLock);
    q = g_proxyQ;
    if (q) q->lpVtbl->AddRef(q);
    ReleaseSRWLockShared(&g_proxyQLock);
    if (!q) return NULL;
    q->lpVtbl->GetDevice(q, &IID_ID3D12Device, (void**)&d);
    if (d) d->lpVtbl->Release(d);
    if (d == dev) return q;
    if (!logged++) SLOG("PRESENT: the proxy's queue %p is on another device and is not used", (void*)q);
    q->lpVtbl->Release(q);
    return NULL;
}
static HRESULT STDMETHODCALLTYPE HkQueueWait(ID3D12CommandQueue* q, ID3D12Fence* f, UINT64 v) {
    PrSiteTls* const t = &t_site;
    t->wait = q;
    t->wait_epoch = g_epoch;
    if (t->in_proxy && !t->proxy_waited) {
        // Only adopt a DIRECT queue that is the game's own rendering queue (or any DIRECT queue if no game submit
        // has been observed yet). Under Intel XeSS-FG on startup / loading screens, libxess_fg calls Wait() on its
        // own present queue (to wait for the game's queue) or on a non-DIRECT queue; drawing onto that foreign queue
        // in BeforeProxyPresent runs before the Wait() fence and races with the game's render pass, causing flicker.
        const LONG e = g_epoch, any_e = InterlockedCompareExchange(&g_anyEpoch, 0, 0);
        ID3D12CommandQueue* const own = OwnQueue();
        ID3D12CommandQueue* const any = any_e == e ? g_anyQ : NULL;
        const int32_t have_game = (own != NULL) || (any != NULL);
        const int32_t is_game_q = (q == own) || (q == any);
        if (QueueIsDirect(q) && (!have_game || is_game_q)) {
            t->proxy_waited = 1;
            NoteProxyQueue(q);
        }
    }
    return g_origWait(q, f, v);
}

// The game's presenting queue when the swapchain does not name it: referenced, or NULL (the site tries again next frame). It must
// belong to the device that owns the back buffers. thread_q: the presenter's own, already known.
static ID3D12CommandQueue* CapturedQueue(IDXGISwapChain* sc, ID3D12CommandQueue* thread_q, uint32_t role) {
    static LONG logged;
    PrSiteTls* const t = &t_site;
    const LONG e = g_epoch, any_epoch = InterlockedCompareExchange(&g_anyEpoch, 0, 0);
    ID3D12CommandQueue* const any = g_anyQ;
    ID3D12CommandQueue* q = thread_q;
    ID3D12Device *qd = NULL, *bd = NULL;
    ID3D12Resource* buf = NULL;
    int32_t ok;
    if (!q) {
        const int32_t k = PrPickQueue(t->own != NULL, (uint32_t)t->own_epoch, any != NULL, (uint32_t)any_epoch, (uint32_t)e, role);
        q = k == 1 ? t->own : k == 2 ? any : NULL;
    }
    if (!q) {
        if ((t->own || any) && logged != e) {  // once per swapchain change
            logged = e;
            SLOG("PRESENT: queues from before the swapchain change are not used (this thread %p, any thread %p): waiting for the game's next "
                 "DIRECT submission", (void*)t->own, (void*)any);
        }
        return NULL;
    }
    q->lpVtbl->AddRef(q);
    q->lpVtbl->GetDevice(q, &IID_ID3D12Device, (void**)&qd);
    if (SUCCEEDED(sc->lpVtbl->GetBuffer(sc, 0, &IID_ID3D12Resource, (void**)&buf)) && buf) buf->lpVtbl->GetDevice(buf, &IID_ID3D12Device, (void**)&bd);
    ok = qd && (!bd || bd == qd);
    SLOG("PRESENT: captured DIRECT queue %p (%s, %s thread), device %p; back buffer device %p: %s", (void*)q, WHERE(*(void**)q),
         q == OwnQueue() ? "this" : thread_q ? "this presenter" : "another game", (void*)qd, (void*)bd, ok ? "used" : "another device, not used");
    if (bd) bd->lpVtbl->Release(bd);
    if (buf) buf->lpVtbl->Release(buf);
    if (qd) qd->lpVtbl->Release(qd);
    if (ok) return q;
    q->lpVtbl->Release(q);
    return NULL;
}
