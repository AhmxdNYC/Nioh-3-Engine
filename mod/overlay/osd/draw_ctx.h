// ---- D3D12 drawing context (one per swapchain; rebuilt when the presenting swapchain changes) -----------------------
template <class T>
void SafeRelease(T*& p) {
    if (p) p->Release();
    p = nullptr;
}

struct Ctx {
    IDXGISwapChain* sc = nullptr;    // identity only - NO reference held (would block the game's swapchain teardown)
    IDXGISwapChain3* sc3 = nullptr;  // same object, no reference held; only used inside its own Present
    ID3D12CommandQueue* q = nullptr;
    ID3D12Device* dev = nullptr;
    ID3D12Fence* fence = nullptr;
    HANDLE ev = nullptr;
    uint64_t fenceVal = 0, slotVal[kRing] = {};
    ID3D12CommandAllocator* alloc[kRing] = {};
    ID3D12GraphicsCommandList* cl = nullptr;
    ID3D12DescriptorHeap* rtv = nullptr;
    UINT rtvInc = 0;
    ID3D12Resource* upload = nullptr;
    uint8_t* mapped = nullptr;
    ID3D12RootSignature* rs = nullptr;
    ID3D12PipelineState* pso = nullptr;
    // controller-display atlases: SRV heap slot 0 = null SRV (nothing uploaded yet), 1 = Xbox, 2 = DualSense (each written once,
    // before any command list references it)
    ID3D12DescriptorHeap* srv = nullptr;
    UINT srvInc = 0;
    ID3D12Resource* tex[2] = {};
    ID3D12Resource* texUp[2] = {};  // staging buffer, released once the copy's fence value passed
    uint64_t texUpVal[2] = {};
    // external layers: SRV heap slots 3 + i; one default-heap texture (exact image size) + one staging buffer each
    ID3D12Resource* ltex[kLayers] = {};
    ID3D12Resource* lstage[kLayers] = {};
    uint8_t* lmap[kLayers] = {};
    UINT lpitch[kLayers] = {};
    int lw[kLayers] = {}, lh[kLayers] = {};
    uint64_t lgen[kLayers] = {}, lstageVal[kLayers] = {};
    bool lready[kLayers] = {};  // texture holds an image and is in PIXEL_SHADER_RESOURCE
    DXGI_FORMAT psoFmt = DXGI_FORMAT_UNKNOWN;
    uint64_t frame = 0;
    int64_t lastPresent = 0;
    bool qFallback = false;  // q came from ExecuteCommandLists, not from the swapchain
    bool ok = false;
};
Ctx g_ctx;
// #173519 (human #173504 'overlays flickering crazy'): with FSR frame generation the proxy present (#172664) draws into
// the REAL frames only; the generated frames in between are built from the game's own FG inputs, so the overlay showed
// on every other displayed frame. The FG presenter presents every displayed frame on the real swapchain, whose own
// present queue (IDXGISwapChain::GetDevice) is ordered with that Present: a second context there draws the overlay
// onto real and generated frames alike, after FidelityFX's composite and before the flip.
Ctx g_fgCtx;
bool g_fgCtxDead = false;          // the presenter's swapchain gave no DIRECT queue of its own: proxy drawing stays
int g_fgQueueWaits = 0;  // presents waited for a presenter queue since the last good build
// #190920: a rebuild cap over a whole session turned the overlay off for good after 16 normal frame-generation toggles
// or menu visits (the game pauses FG in menus). Only rebuilds that come too fast (two presenters fighting) stop it now.
constexpr int kChurnBuilds = 16;
constexpr double kChurnSecs = 30.0;
struct Churn {
    int64_t at[kChurnBuilds] = {};
    int n = 0;
};
// true = kChurnBuilds rebuilds already happened inside the last kChurnSecs
bool Churning(const Churn& c, int64_t now) {
    return c.n >= kChurnBuilds && Secs(now - c.at[c.n % kChurnBuilds]) < kChurnSecs;
}
void NoteBuild(Churn& c, int64_t now) { c.at[c.n++ % kChurnBuilds] = now; }
Churn g_fgChurn;
volatile LONG64 g_fgDrawAt = 0;    // last QPC the presenter drew the overlay
bool FgDrawLive(int64_t now) {
    const LONG64 at = g_fgDrawAt;
    return at && (double)(now - at) / (double)g_freq.QuadPart < 0.1;
}
IDXGISwapChain* g_bad[8] = {};
int g_badN = 0;
int g_ctxBuilds = 0;
Churn g_ctxChurn;  // main overlay context rebuilds (see Churning)
bool g_needQueue = false;  // last BuildCtx failed only because no game DIRECT queue was captured yet
int g_queueWaits = 0;
bool g_queueWaitLogged = false;  // GH #215: the 'retrying' line once per wait streak, not on every present

// Only submissions made by the game itself (Nioh3.exe) or through Streamline's interposer count: the queues that FSR's
// frame-interpolation library (and other middleware) creates internally are DIRECT too, die with their swapchain, and
// crashed the game ~2 s after FG ON -> OFF under Proton (v9 log) when one of them was picked as the overlay queue.
uintptr_t g_eclExeLo = 0, g_eclExeHi = 0, g_eclSlLo = 0, g_eclSlHi = 0;
bool InGameModule(uintptr_t a) {
    static volatile LONG tries = 0;
    auto range = [](HMODULE m, uintptr_t& lo, uintptr_t& hi) {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(m);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const uint8_t*>(m) + dos->e_lfanew);
        lo = (uintptr_t)m;
        hi = lo + nt->OptionalHeader.SizeOfImage;
    };
    if (!g_eclExeHi) {
        if (HMODULE m = GetModuleHandleW(nullptr)) range(m, g_eclExeLo, g_eclExeHi);
    }
    if (!g_eclSlHi && (InterlockedIncrement(&tries) & 63) == 1) {  // sl.interposer may load late - look now and then
        if (HMODULE m = GetModuleHandleW(L"sl.interposer.dll")) range(m, g_eclSlLo, g_eclSlHi);
    }
    return (a >= g_eclExeLo && a < g_eclExeHi) || (g_eclSlHi && a >= g_eclSlLo && a < g_eclSlHi);
}
// True when the instruction that ends at 'ra' (inside Nioh3.exe) is a call through vtable slot 10 = the game calling
// ID3D12CommandQueue::ExecuteCommandLists itself: call [reg+50h] (FF 50..57 50, rsp form FF 54 24 50, an optional REX
// prefix before FF changes nothing here) or the disp32 form FF 90..97 50 00 00 00. Nioh3.exe+4F9114 is FF 50 50.
bool IsEclCallSite(uintptr_t ra) {
    if (ra - 6 < g_eclExeLo || ra > g_eclExeHi) return false;
    const auto* b = reinterpret_cast<const uint8_t*>(ra);
    if (b[-3] == 0xFF && (b[-2] & 0xF8) == 0x50 && b[-2] != 0x54 && b[-1] == 0x50) return true;
    if (b[-4] == 0xFF && b[-3] == 0x54 && b[-2] == 0x24 && b[-1] == 0x50) return true;
    if (b[-6] == 0xFF && (b[-5] & 0xF8) == 0x90 && b[-5] != 0x94 && b[-4] == 0x50 && b[-3] == 0 && b[-2] == 0 && b[-1] == 0)
        return true;
    return false;
}
// GH #215: a capture tool's hook can sit in front of ours. Medal's recorder (gh215u, Main PC) re-hooks
// ExecuteCommandLists after every swapchain recreate, so after the first frame-generation switch every game submit
// arrived from medal-hook64-v2.dll+11D72 (11045 calls, 0 counted as game): no game DIRECT queue was ever captured
// again and the overlay waited forever. When the return address is outside the game, look up to two frames further
// up the stack (the hook's thunk; frames in between must be that same module) for the game's own ExecuteCommandLists
// call site. Only a frame in Nioh3.exe that is that exact call (IsEclCallSite) or a Streamline interposer frame counts,
// so middleware queues (FSR frame interpolation, called from some other game frame) still never count.
bool CallerIsGame(const void* ra) {
    const uintptr_t a = (uintptr_t)ra;
    if (InGameModule(a)) return true;
    void* fr[8];
    const USHORT got = RtlCaptureStackBackTrace(0, 8, fr, nullptr);
    for (USHORT i = 0; i < got; ++i) {
        if ((uintptr_t)fr[i] != a) continue;
        for (USHORT j = i + 1; j < got && j <= i + 2; ++j) {
            const uintptr_t up = (uintptr_t)fr[j];
            if (g_eclSlHi && up >= g_eclSlLo && up < g_eclSlHi) return true;
            if (up >= g_eclExeLo && up < g_eclExeHi) return IsEclCallSite(up);
            // a frame between the hook and the game must be the hook's own module, so a submit from middleware the
            // game called (FSR's own queues) never counts
            HMODULE hook = nullptr, m = nullptr;
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCWSTR)ra, &hook);
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCWSTR)fr[j], &m);
            if (!hook || m != hook) return false;
        }
        return false;
    }
    return false;  // the hook frame was not found (no unwind data): not counted, as before
}

void STDMETHODCALLTYPE HkExecuteCommandLists(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* lists);
// GH #215 ECL caller census (diagnostic, log only). After the swapchain-epoch fix the game never again made a counted
// DIRECT submit after the first frame-generation start (gh215t 03:49:55 -> 03:59, FG on and off): g_gameSubmits stood
// still and the overlay waited forever, while the game kept presenting. This names who really calls ExecuteCommandLists
// for ~3 s after the hook install and after every presenting-swapchain change: return-address module, how many calls,
// how many CallerIsGame counted, queue type, thread; plus whether vtable slot 10 still holds our hook.
struct EclDiagRow {
    HMODULE mod;
    const void* ra;
    LONG calls, game, direct;
    ID3D12CommandQueue* lastQ;
    int lastType;
    DWORD tid;
};
constexpr int kEclDiagRows = 12;
EclDiagRow g_eclDiag[kEclDiagRows] = {};
int g_eclDiagN = 0;
LONG g_eclDiagOther = 0;  // calls that did not fit the table
SRWLOCK g_eclDiagLock = SRWLOCK_INIT;
volatile LONG g_eclDiagOn = 0;
int64_t g_eclDiagUntil = 0;
const char* g_eclDiagWhy = "";
int g_eclDiagDumps = 0;
void** g_eclSlot = nullptr;  // queue vtable slot 10 we patched

void EclDiagNote(const void* ra, ID3D12CommandQueue* q, bool game) {
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)ra, &m);
    AcquireSRWLockExclusive(&g_eclDiagLock);
    EclDiagRow* r = nullptr;
    for (int i = 0; i < g_eclDiagN; ++i)
        if (g_eclDiag[i].mod == m && (m || g_eclDiag[i].ra == ra)) r = &g_eclDiag[i];
    if (!r && g_eclDiagN < kEclDiagRows) {
        r = &g_eclDiag[g_eclDiagN++];
        *r = EclDiagRow{m, ra, 0, 0, 0, nullptr, -1, 0};
    }
    if (r) {
        ++r->calls;
        if (game) ++r->game;
        if (q != r->lastQ) {  // GetDesc only when this row's queue changes (the queue is alive: it is being called)
            r->lastQ = q;
            r->lastType = (int)q->GetDesc().Type;
        }
        if (r->lastType == D3D12_COMMAND_LIST_TYPE_DIRECT) ++r->direct;
        r->ra = ra;
        r->tid = GetCurrentThreadId();
    } else {
        ++g_eclDiagOther;
    }
    ReleaseSRWLockExclusive(&g_eclDiagLock);
}
void EclDiagStart(const char* why) {
    if (g_eclDiagDumps >= 12) return;  // a session with many switches logs the first 12 windows only
    AcquireSRWLockExclusive(&g_eclDiagLock);
    g_eclDiagN = 0;
    g_eclDiagOther = 0;
    g_eclDiagWhy = why;
    g_eclDiagUntil = Qpc() + 3 * g_freq.QuadPart;
    ReleaseSRWLockExclusive(&g_eclDiagLock);
    InterlockedExchange(&g_eclDiagOn, 1);
}
void EclDiagMaybeDump(int64_t now) {
    if (!g_eclDiagOn || now < g_eclDiagUntil) return;
    InterlockedExchange(&g_eclDiagOn, 0);
    ++g_eclDiagDumps;
    AcquireSRWLockExclusive(&g_eclDiagLock);
    const void* slotNow = g_eclSlot ? *(void* volatile*)g_eclSlot : nullptr;
    OLOG("ECL census (3 s %s, GH #215): %d caller module(s), %ld more calls untracked; queue vtable slot 10 = %s; game "
         "submits so far %ld; capture epoch %ld, last counted DIRECT queue %p (epoch %ld)", g_eclDiagWhy, g_eclDiagN,
         (long)g_eclDiagOther, slotNow == (const void*)&HkExecuteCommandLists ? "our hook" : ModuleOf(slotNow).c_str(),
         (long)g_gameSubmits, (long)QEpoch(), (void*)g_lastDirectQ, (long)g_lastDirectEpoch);
    for (int i = 0; i < g_eclDiagN; ++i) {
        const EclDiagRow& r = g_eclDiag[i];
        OLOG("  ECL caller %s: %ld calls (%ld counted as game, %ld on DIRECT), last queue %p type %d, thread %lu",
             ModuleOf(r.ra).c_str(), (long)r.calls, (long)r.game, (long)r.direct, (void*)r.lastQ, r.lastType,
             (unsigned long)r.tid);
    }
    ReleaseSRWLockExclusive(&g_eclDiagLock);
}

void STDMETHODCALLTYPE HkExecuteCommandLists(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* lists) {
    static thread_local bool lastIsDirect = false;
    // #168393 FGS ([Profiler] FgStamp = 0): GPU timestamps around this submission (our two lists join the caller's)
    fgstamp::Call fgsCall;
    struct FgsDone {
        fgstamp::Call& c;
        bool on;
        ~FgsDone() { if (on) fgstamp::After(c); }
    } fgsDone{fgsCall, fgstamp::g_on != 0 && fgstamp::Before(q, n, lists, _ReturnAddress(), fgsCall)};
    const bool fromGame = CallerIsGame(_ReturnAddress());  // once per call (GH #215: may walk the stack)
    tilestats::OnEcl(q, n, fromGame);  // before g_origEcl for EVERY caller (TileBatch correctness)
    struct GqDone {   // GQ_Submit (#149048): after the original call on every return path (no-op unless OnEcl armed this thread)
        bool on;
        ~GqDone() { if (on) gp::OnEclDone(); }
    } gqDone{gp::GqHeads() != 0};
    if (gp::GqHeads() || gp::FcEcl()) gp::OnEcl(q, n, (void* const*)lists, _ReturnAddress(), fromGame);  // 1.7.40 GQ
    if (g_eclDiagOn) EclDiagNote(_ReturnAddress(), q, fromGame);  // GH #215 census (3 s windows)
    if (!fromGame) {
        // 1.7.60-cbu2 CBF: the game's own submissions arrive here too when another hook sits in front of this one (RPF's
        // ExecuteCommandLists thunk: the return address is in the ASI); copying staged constants early is always safe
        if (cbvstage::OnEcl(q, n, lists, reinterpret_cast<cbvstage::EclFn>(g_origEcl))) return;
        g_origEcl(q, n, lists);
        return;
    }
    g_gameSubmits = g_gameSubmits + 1;
    const LONG qe = QEpoch();
    if (q != t_lastQ || qe != t_lastQEpoch) {  // GetDesc only when this thread switches queues (a few times per frame at most)
        t_lastQ = q;                           // or after a swapchain change (a freed queue's address can come back)
        t_lastQEpoch = qe;
        lastIsDirect = q->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT;
    }
    if (lastIsDirect) {
        t_lastDirectQ = q;
        t_lastDirectEpoch = qe;
        g_lastDirectQ = q;
        if (g_lastDirectEpoch != qe) InterlockedExchange(&g_lastDirectEpoch, qe);  // after the queue (AnyDirectQ order)
    }
    scenemirror::OnEcl(q);  // 1.7.57 SBM: this queue waits for the latest scene-buffer copy (once per copy)
    // 1.7.60-cbu2 CBF: staged constants copied to the VRAM ring first (prologue mode submits the game lists itself)
    if (cbvstage::OnEcl(q, n, lists, reinterpret_cast<cbvstage::EclFn>(g_origEcl))) return;
    // 1.7.52/54 CM: mirror copies first; the inline mode submits a prologue list + the game's lists itself (true)
    if (upmirror::OnEcl(q, n, lists, reinterpret_cast<upmirror::EclFn>(g_origEcl))) return;
    g_origEcl(q, n, lists);
}

// Another thread's game DIRECT queue is safe only when this thread is not the FSR presenter. With FG off the
// game's Present (empty thread name, Nioh3.exe) is not the thread that calls ExecuteCommandLists, so refusing
// that queue left the menu blank after 600 frames. The FSR presenter must wait for its own queue.
bool OtherThreadQueueOk() {
    return g_anyThreadQueue || (!t_isFsr && !t_foreign);  // GH #133/#134: the DLSS-G pacer is a presenter like FSR's
}

// The game's presenting queue when the swapchain won't say. Returns an AddRef'd queue, or nullptr (the caller
// retries for up to 600 frames). The queue must belong to the device that owns the back buffers.
ID3D12CommandQueue* CapturedQueue(IDXGISwapChain* sc) {
    if (!g_origEcl) return nullptr;
    ID3D12CommandQueue* const own = ThreadDirectQ();
    ID3D12CommandQueue* q = own ? own : OtherThreadQueueOk() ? AnyDirectQ() : nullptr;
    if (!q) {
        static volatile LONG loggedEpoch = 0;  // once per swapchain change (the caller retries every frame)
        if (((t_lastDirectQ && !own) || (g_lastDirectQ && !AnyDirectQ())) &&
            InterlockedExchange(&loggedEpoch, QEpoch()) != QEpoch())
            OLOG("queue capture from before the swapchain change not used (this thread %p, any thread %p) - waiting for "
                 "the game's next DIRECT submit (GH #215)", (void*)t_lastDirectQ, (void*)g_lastDirectQ);
        return nullptr;
    }
    q->AddRef();
    ID3D12Device *qDev = nullptr, *bufDev = nullptr;
    ID3D12Resource* buf = nullptr;
    q->GetDevice(IID_PPV_ARGS(&qDev));
    if (SUCCEEDED(sc->GetBuffer(0, IID_PPV_ARGS(&buf))) && buf) buf->GetDevice(IID_PPV_ARGS(&bufDev));
    const bool match = qDev && (!bufDev || bufDev == qDev);
    OLOG("captured DIRECT queue %p (%s, %s thread), device %p (%s); back buffer device %p (%s) -> %s", (void*)q,
         ModuleOf(*(void**)q).c_str(), q == own ? "presenting" : (t_isFsr ? "other-FSR" : "other-game"), (void*)qDev,
         qDev ? ModuleOf(*(void**)qDev).c_str() : "-", (void*)bufDev, bufDev ? ModuleOf(*(void**)bufDev).c_str() : "-",
         match ? (bufDev ? "same device, using it" : "back buffer device unknown, using it") : "DIFFERENT device, not used");
    if (bufDev) bufDev->Release();
    if (buf) buf->Release();
    if (qDev) qDev->Release();
    if (!match) {
        q->Release();
        return nullptr;
    }
    return q;
}

bool IsBad(IDXGISwapChain* sc) {
    for (int i = 0; i < g_badN; ++i)
        if (g_bad[i] == sc) return true;
    return false;
}
void MarkBad(IDXGISwapChain* sc) {
    static int next = 0;
    g_bad[next] = sc;
    next = (next + 1) % 8;
    g_badN = std::min(g_badN + 1, 8);
}

void WaitIdle(Ctx& c, DWORD ms) {
    if (!c.fence || !c.ev || c.fence->GetCompletedValue() >= c.fenceVal) return;
    if (SUCCEEDED(c.fence->SetEventOnCompletion(c.fenceVal, c.ev))) WaitForSingleObject(c.ev, ms);
}

std::atomic<uint64_t> g_coverContextGeneration{1};
void DestroyCtx(Ctx& c) {
    if (&c == &g_ctx) fwarp::Reset();  // FrameWarp: resources belong to this context's device/queue
    g_coverContextGeneration.fetch_add(1);
    WaitIdle(c, 1500);  // the old context's last submission must be done before anything it uses is released
    if (c.upload && c.mapped) c.upload->Unmap(0, nullptr);
    for (int i = 0; i < 2; ++i) {
        SafeRelease(c.tex[i]);
        SafeRelease(c.texUp[i]);
    }
    for (int i = 0; i < kLayers; ++i) {
        if (c.lstage[i] && c.lmap[i]) c.lstage[i]->Unmap(0, nullptr);
        SafeRelease(c.lstage[i]);
        SafeRelease(c.ltex[i]);
    }
    SafeRelease(c.srv);
    SafeRelease(c.pso);
    SafeRelease(c.rs);
    SafeRelease(c.upload);
    SafeRelease(c.rtv);
    SafeRelease(c.cl);
    for (auto& a : c.alloc) SafeRelease(a);
    SafeRelease(c.fence);
    if (c.ev) CloseHandle(c.ev);
    devremoved::Forget(c.dev);
    SafeRelease(c.dev);
    SafeRelease(c.q);
    c = Ctx{};
}

#define CHECK(expr, what)                                                                     \
    do {                                                                                      \
        HRESULT hr_ = (expr);                                                                 \
        if (FAILED(hr_)) {                                                                    \
            OLOG("%s failed (hr %08lX) - overlay off for this swapchain", what, (unsigned long)hr_); \
            return false;                                                             \
        }                                                                                     \
    } while (0)

bool BuildCtx(Ctx& c, IDXGISwapChain* sc) {
    c.sc = sc;
    ++g_ctxBuilds;
    IDXGISwapChain3* sc3 = nullptr;
    CHECK(sc->QueryInterface(IID_PPV_ARGS(&sc3)), "QueryInterface(IDXGISwapChain3)");
    c.sc3 = sc3;
    sc3->Release();  // keep the raw pointer only
    g_needQueue = false;
    HRESULT qhr = sc->GetDevice(IID_PPV_ARGS(&c.q));
    if (FAILED(qhr) || !c.q) {
        c.q = CapturedQueue(sc);
        if (!c.q) {
            g_needQueue = (g_origEcl != nullptr);
            if (!g_needQueue || !g_queueWaitLogged)
                OLOG("IDXGISwapChain::GetDevice(ID3D12CommandQueue) failed (hr %08lX) and %s", (unsigned long)qhr,
                     g_origEcl ? "no usable game queue captured yet - retrying for up to 600 frames"
                               : "ExecuteCommandLists isn't hooked - overlay off for this swapchain");
            if (g_needQueue) g_queueWaitLogged = true;
            return false;
        }
        c.qFallback = true;
        g_queueWaits = 0;
        g_queueWaitLogged = false;
        OLOG("IDXGISwapChain::GetDevice(ID3D12CommandQueue) failed (hr %08lX, swapchain %s) - drawing on the game's "
             "captured DIRECT queue instead", (unsigned long)qhr, ModuleOf(*(void**)sc).c_str());
    }
    dxgidiag::QueueInfo(sc, c.q, c.qFallback);
    const D3D12_COMMAND_QUEUE_DESC qd = c.q->GetDesc();
    if (qd.Type != D3D12_COMMAND_LIST_TYPE_DIRECT) {
        OLOG("swapchain queue is type %d, not DIRECT - overlay off for this swapchain", (int)qd.Type);
        return false;
    }
    CHECK(c.q->GetDevice(IID_PPV_ARGS(&c.dev)), "ID3D12CommandQueue::GetDevice");
    devremoved::NoteDevice(c.dev);  // crash report asks it for GetDeviceRemovedReason (#96825)
    gpuopt::ObserveVrsDevice(c.dev);  // capability probe also runs with VRS off
    DXGI_SWAP_CHAIN_DESC sd{};
    sc->GetDesc(&sd);
    OLOG("swapchain %p: %ux%u fmt %d, %u buffers, swap effect %d, flags %X; queue %p (%s), device %p", (void*)sc,
         sd.BufferDesc.Width, sd.BufferDesc.Height, (int)sd.BufferDesc.Format, sd.BufferCount, (int)sd.SwapEffect,
         sd.Flags, (void*)c.q, ModuleOf(*(void**)c.q).c_str(), (void*)c.dev);

    CHECK(c.dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&c.fence)), "CreateFence");
    c.ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!c.ev) { OLOG("CreateEvent failed"); return false; }
    for (auto& a : c.alloc) CHECK(c.dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a)), "CreateCommandAllocator");
    CHECK(c.dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, c.alloc[0], nullptr, IID_PPV_ARGS(&c.cl)), "CreateCommandList");
    CHECK(c.cl->Close(), "CommandList::Close");

    D3D12_DESCRIPTOR_HEAP_DESC hd{};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    hd.NumDescriptors = kRing;
    CHECK(c.dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&c.rtv)), "CreateDescriptorHeap(RTV)");
    c.rtvInc = c.dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    D3D12_DESCRIPTOR_HEAP_DESC sh{};
    sh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    sh.NumDescriptors = 3 + kLayers;
    sh.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    CHECK(c.dev->CreateDescriptorHeap(&sh, IID_PPV_ARGS(&c.srv)), "CreateDescriptorHeap(SRV)");
    c.srvInc = c.dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    {
        D3D12_SHADER_RESOURCE_VIEW_DESC nd{};
        nd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        nd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        nd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        nd.Texture2D.MipLevels = 1;
        D3D12_CPU_DESCRIPTOR_HANDLE h = c.srv->GetCPUDescriptorHandleForHeapStart();
        for (int i = 0; i < 3 + kLayers; ++i, h.ptr += c.srvInc) c.dev->CreateShaderResourceView(nullptr, &nd, h);
    }

    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = kFontCb + (UINT64)kRing * kSlotBytes;
    rd.Height = 1;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    CHECK(c.dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                         IID_PPV_ARGS(&c.upload)),
          "CreateCommittedResource(upload)");
    D3D12_RANGE none{0, 0};
    void* m = nullptr;
    CHECK(c.upload->Map(0, &none, &m), "Map(upload)");
    c.mapped = (uint8_t*)m;
    memset(c.mapped, 0, kFontCb);
    memcpy(c.mapped, n3_osd_strokes, sizeof(n3_osd_strokes));

    using SerializeFn = HRESULT(WINAPI*)(const D3D12_ROOT_SIGNATURE_DESC*, D3D_ROOT_SIGNATURE_VERSION, ID3DBlob**, ID3DBlob**);
    HMODULE d3d12 = GetModuleHandleW(L"d3d12.dll");
    auto serialize = d3d12 ? reinterpret_cast<SerializeFn>(GetProcAddress(d3d12, "D3D12SerializeRootSignature")) : nullptr;
    if (!serialize) { OLOG("D3D12SerializeRootSignature not found"); return false; }
    D3D12_ROOT_PARAMETER rp[3]{};
    rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    rp[0].Descriptor.ShaderRegister = 0;
    rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    rp[1].Constants.ShaderRegister = 1;
    rp[1].Constants.Num32BitValues = 4;
    rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_DESCRIPTOR_RANGE range{};  // t0: controller-display atlas
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    range.BaseShaderRegister = 0;
    rp[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rp[2].DescriptorTable.NumDescriptorRanges = 1;
    rp[2].DescriptorTable.pDescriptorRanges = &range;
    rp[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC ss{};
    ss.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    ss.AddressU = ss.AddressV = ss.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    ss.MaxLOD = D3D12_FLOAT32_MAX;
    ss.ShaderRegister = 0;
    ss.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC rsd{};
    rsd.NumParameters = 3;
    rsd.pParameters = rp;
    rsd.NumStaticSamplers = 1;
    rsd.pStaticSamplers = &ss;
    rsd.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
    ID3DBlob* blob = nullptr;
    ID3DBlob* err = nullptr;
    HRESULT hr = serialize(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err);
    if (FAILED(hr)) {
        OLOG("D3D12SerializeRootSignature failed (hr %08lX) %s", (unsigned long)hr,
             err ? (const char*)err->GetBufferPointer() : "");
        SafeRelease(err);
        return false;
    }
    SafeRelease(err);
    hr = c.dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&c.rs));
    SafeRelease(blob);
    CHECK(hr, "CreateRootSignature");
    c.ok = true;
    OLOG("drawing context ready (build #%d)", g_ctxBuilds);
    return true;
}

// fixed blend / rasterizer / depth state of the overlay pipeline (EnsurePso)
static __forceinline void EnsurePsoState(D3D12_GRAPHICS_PIPELINE_STATE_DESC& d) {
    D3D12_RENDER_TARGET_BLEND_DESC& b = d.BlendState.RenderTarget[0];
    b.BlendEnable = TRUE;
    b.SrcBlend = D3D12_BLEND_SRC_ALPHA;
    b.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    b.BlendOp = D3D12_BLEND_OP_ADD;
    b.SrcBlendAlpha = D3D12_BLEND_ZERO;
    b.DestBlendAlpha = D3D12_BLEND_ONE;
    b.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    b.LogicOp = D3D12_LOGIC_OP_NOOP;
    b.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    d.SampleMask = UINT_MAX;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    d.RasterizerState.DepthClipEnable = TRUE;
    d.DepthStencilState.DepthEnable = FALSE;
    d.DepthStencilState.StencilEnable = FALSE;
}

bool EnsurePso(Ctx& c, DXGI_FORMAT fmt) {
    if (c.pso && c.psoFmt == fmt) return true;
    switch (fmt) {
        case DXGI_FORMAT_R8G8B8A8_UNORM:
        case DXGI_FORMAT_B8G8R8A8_UNORM:
        case DXGI_FORMAT_R10G10B10A2_UNORM:
        case DXGI_FORMAT_R16G16B16A16_FLOAT:
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: break;
        default: OLOG("back buffer format %d not supported - overlay off for this swapchain", (int)fmt); return false;
    }
    if (c.pso) {
        WaitIdle(c, 500);  // in-flight lists still reference the old PSO
        SafeRelease(c.pso);
    }
    static const D3D12_INPUT_ELEMENT_DESC il[4] = {
        {"RECT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
        {"GLYPH", 0, DXGI_FORMAT_R32_UINT, 0, 16, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
        {"COLOR", 0, DXGI_FORMAT_R32_UINT, 0, 20, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
        {"UV", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
    };
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
    d.pRootSignature = c.rs;
    d.VS = {kOsdVS, sizeof(kOsdVS)};
    d.PS = {kOsdPS, sizeof(kOsdPS)};
    EnsurePsoState(d);
    d.InputLayout = {il, 4};
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.NumRenderTargets = 1;
    d.RTVFormats[0] = fmt;
    d.SampleDesc.Count = 1;
    CHECK(c.dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&c.pso)), "CreateGraphicsPipelineState");
    c.psoFmt = fmt;
    OLOG("pipeline created for back buffer format %d", (int)fmt);
    return true;
}

// records the upload of a decoded controller-display atlas into this frame's command list (once per skin and context) and
// writes its SRV. false = could not (the pad group is then dropped for this frame; logged once).
bool EnsurePadTexture(Ctx& c, int skin) {
    if (c.tex[skin]) return true;
    static bool logged = false;
    if (g_padAtlas[skin].state != 2) return false;
    const padviz_png::Atlas& A = g_padAtlas[skin].a;
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC td{};
    td.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    td.Width = (UINT64)A.w;
    td.Height = (UINT)A.h;
    td.DepthOrArraySize = 1;
    td.MipLevels = (UINT16)A.levels;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    ID3D12Resource* tex = nullptr;
    HRESULT hr = c.dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &td, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                IID_PPV_ARGS(&tex));
    if (FAILED(hr) || !tex) {
        if (!logged) OLOG("controller display: CreateCommittedResource(atlas) failed (hr %08lX)", (unsigned long)hr);
        logged = true;
        return false;
    }
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp[12]{};
    UINT rows[12]{};
    UINT64 rowBytes[12]{}, total = 0;
    c.dev->GetCopyableFootprints(&td, 0, (UINT)A.levels, 0, fp, rows, rowBytes, &total);
    D3D12_HEAP_PROPERTIES up{};
    up.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC bd{};
    bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    bd.Width = total;
    bd.Height = 1;
    bd.DepthOrArraySize = 1;
    bd.MipLevels = 1;
    bd.SampleDesc.Count = 1;
    bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ID3D12Resource* stage = nullptr;
    uint8_t* m = nullptr;
    hr = c.dev->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&stage));
    D3D12_RANGE none{0, 0};
    if (FAILED(hr) || !stage || FAILED(stage->Map(0, &none, (void**)&m))) {
        if (!logged) OLOG("controller display: atlas staging buffer failed (hr %08lX)", (unsigned long)hr);
        logged = true;
        SafeRelease(stage);
        tex->Release();
        return false;
    }
    int lw = A.w, lh = A.h;
    for (int l = 0; l < A.levels; ++l) {
        const size_t srcRow = (size_t)lw * 4;
        for (UINT y = 0; y < rows[l] && y < (UINT)lh; ++y)
            memcpy(m + fp[l].Offset + (size_t)y * fp[l].Footprint.RowPitch, &A.px[A.off[l] + y * srcRow], srcRow);
        D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
        dst.pResource = tex;
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.SubresourceIndex = (UINT)l;
        src.pResource = stage;
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint = fp[l];
        c.cl->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        lw = std::max(1, lw / 2);
        lh = std::max(1, lh / 2);
    }
    stage->Unmap(0, nullptr);
    D3D12_RESOURCE_BARRIER br{};
    br.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    br.Transition.pResource = tex;
    br.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    br.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
    br.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    c.cl->ResourceBarrier(1, &br);
    D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sd.Texture2D.MipLevels = (UINT)A.levels;
    D3D12_CPU_DESCRIPTOR_HANDLE h = c.srv->GetCPUDescriptorHandleForHeapStart();
    h.ptr += (SIZE_T)(1 + skin) * c.srvInc;
    c.dev->CreateShaderResourceView(tex, &sd, h);
    c.tex[skin] = tex;
    c.texUp[skin] = stage;
    c.texUpVal[skin] = c.fenceVal + 1;  // the Signal that follows this frame's ExecuteCommandLists
    OLOG("controller display: %s atlas uploaded (%dx%d, %d mips, %llu KB)", skin ? "DualSense" : "Xbox", A.w, A.h, A.levels,
         (unsigned long long)(total >> 10));
    return true;
}

// external layer i: (re)creates its texture when the image size changes and records the copy of a new image into this frame's
// command list. Called after the frame slot's fence wait. false = nothing drawable for it this frame.
bool UpdateLayer(Ctx& c, int i, const ExtLayer& L) {
    static bool logged = false;
    if (c.ltex[i] && (c.lw[i] != L.w || c.lh[i] != L.h)) {
        WaitIdle(c, 500);  // in-flight frames still sample the old texture / read the old staging buffer
        if (c.lmap[i]) c.lstage[i]->Unmap(0, nullptr);
        SafeRelease(c.lstage[i]);
        SafeRelease(c.ltex[i]);
        c.lmap[i] = nullptr;
        c.lready[i] = false;
        c.lgen[i] = 0;
    }
    if (!c.ltex[i]) {
        D3D12_HEAP_PROPERTIES hp{};
        hp.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC td{};
        td.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        td.Width = (UINT64)L.w;
        td.Height = (UINT)L.h;
        td.DepthOrArraySize = 1;
        td.MipLevels = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        HRESULT hr = c.dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &td, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                    IID_PPV_ARGS(&c.ltex[i]));
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
        UINT64 total = 0;
        if (SUCCEEDED(hr)) {
            c.dev->GetCopyableFootprints(&td, 0, 1, 0, &fp, nullptr, nullptr, &total);
            D3D12_HEAP_PROPERTIES up{};
            up.Type = D3D12_HEAP_TYPE_UPLOAD;
            D3D12_RESOURCE_DESC bd{};
            bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
            bd.Width = total;
            bd.Height = 1;
            bd.DepthOrArraySize = 1;
            bd.MipLevels = 1;
            bd.SampleDesc.Count = 1;
            bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            hr = c.dev->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                IID_PPV_ARGS(&c.lstage[i]));
            D3D12_RANGE none{0, 0};
            if (SUCCEEDED(hr)) hr = c.lstage[i]->Map(0, &none, (void**)&c.lmap[i]);
        }
        if (FAILED(hr) || !c.lmap[i]) {
            if (!logged) OLOG("external layer %d: texture %dx%d failed (hr %08lX) - layers off", i, L.w, L.h, (unsigned long)hr);
            logged = true;
            InterlockedExchange(&g_layerFail, 1);
            if (c.lstage[i] && c.lmap[i]) c.lstage[i]->Unmap(0, nullptr);
            c.lmap[i] = nullptr;
            SafeRelease(c.lstage[i]);
            SafeRelease(c.ltex[i]);
            return false;
        }
        c.lpitch[i] = fp.Footprint.RowPitch;
        c.lw[i] = L.w;
        c.lh[i] = L.h;
        c.lstageVal[i] = 0;
        D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
        sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        sd.Texture2D.MipLevels = 1;
        D3D12_CPU_DESCRIPTOR_HANDLE h = c.srv->GetCPUDescriptorHandleForHeapStart();
        h.ptr += (SIZE_T)(3 + i) * c.srvInc;
        c.dev->CreateShaderResourceView(c.ltex[i], &sd, h);
        static int created = 0;
        if (created++ < 8) OLOG("external layer %d: %dx%d texture ready", i, L.w, L.h);
    }
    // a new image: only when the staging buffer's last copy is done (else this frame draws the previous image)
    if (L.gen != c.lgen[i] && c.fence->GetCompletedValue() >= c.lstageVal[i]) {
        const size_t row = (size_t)L.w * 4;
        for (int y = 0; y < L.h; ++y) memcpy(c.lmap[i] + (size_t)y * c.lpitch[i], L.px + (size_t)y * row, row);
        D3D12_RESOURCE_BARRIER br{};
        br.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        br.Transition.pResource = c.ltex[i];
        br.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        if (c.lready[i]) {
            br.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            br.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
            c.cl->ResourceBarrier(1, &br);
        }
        D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
        dst.pResource = c.ltex[i];
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.SubresourceIndex = 0;
        src.pResource = c.lstage[i];
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint.Offset = 0;
        src.PlacedFootprint.Footprint.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        src.PlacedFootprint.Footprint.Width = (UINT)L.w;
        src.PlacedFootprint.Footprint.Height = (UINT)L.h;
        src.PlacedFootprint.Footprint.Depth = 1;
        src.PlacedFootprint.Footprint.RowPitch = c.lpitch[i];
        c.cl->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        br.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        br.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        c.cl->ResourceBarrier(1, &br);
        c.lgen[i] = L.gen;
        c.lstageVal[i] = c.fenceVal + 1;  // the Signal that follows this frame's ExecuteCommandLists
        c.lready[i] = true;
    }
    return c.lready[i];
}

// external layers visible this frame: their quads go after the overlay's (g_n grows); g_layerInst[i] = instance index or -1
void BuildLayers(UINT W, UINT H) {
    for (int i = 0; i < kLayers; ++i) g_layerInst[i] = -1;
    if (g_layerFail) return;
    const uint64_t nowMs = GetTickCount64();
    AcquireSRWLockShared(&g_layerLock);
    {   // 2.0.16-test6: the Boss Rush HUD's on-screen state is logged on every change (test5: whether the end card was on screen was not in the log)
        const ExtLayer& R = g_layer[kRushLayer];
        const int st = !R.on || !R.px ? 0 : nowMs - R.stampMs > (uint64_t)kLayerStaleMs ? 1 : g_rushLayerHide ? 2 : g_rushAboveFade ? 4 : 3;
        static int last = 0;
        if (st != last) {
            static const char* const kSt[] = {"off", "stale (not refreshed for 1 s): hidden", "hidden (game menu / mod menu open)", "drawn (run HUD, under the fade)", "drawn (end card, over the fade)"};
            OLOG("Boss Rush HUD layer: %s -> %s (%dx%d at %d,%d)", kSt[last], kSt[st], R.w, R.h, R.x, R.y);
            last = st;
        }
    }
    for (int i = 0; i < kLayers; ++i) {
        const ExtLayer& L = g_layer[i];
        if (!L.on || !L.px || L.w <= 0 || L.h <= 0 || L.alpha <= 0.0f || nowMs - L.stampMs > (uint64_t)kLayerStaleMs) continue;
        if (i == kRushLayer && g_rushLayerHide) continue;  // Boss Rush HUD: hidden under a game menu / the mod menu (osd/rushhud.h)
        if (g_n >= kMaxInst) break;
        // caller pixels -> back buffer pixels (the same when the back buffer matches the client area); whole pixels keep it sharp
        const float sx = (float)W / (float)L.refW, sy = (float)H / (float)L.refH;
        const float x = std::floor(L.x * sx + 0.5f), y = std::floor(L.y * sy + 0.5f);
        const float w = std::floor(L.w * sx + 0.5f), h = std::floor(L.h * sy + 0.5f);
        const uint32_t a = (uint32_t)std::clamp(L.alpha * 255.0f + 0.5f, 0.0f, 255.0f);
        g_layerInst[i] = g_n;
        g_inst[g_n++] = {x, y, w, h, kSprite, 0x00FFFFFFu | (a << 24), 0, 0, 1, 1};
    }
    ReleaseSRWLockShared(&g_layerLock);
}

// returns true when something was drawn
void NoteProxyQueue(ID3D12CommandQueue* q) {
    if (!q) return;
    AcquireSRWLockExclusive(&g_proxyQLock);
    const bool changed = q != g_proxyQ;
    if (changed) {
        q->AddRef();
        if (g_proxyQ) g_proxyQ->Release();
        g_proxyQ = q;
    }
    ReleaseSRWLockExclusive(&g_proxyQLock);
    if (changed)
        OLOG("FG proxy game queue %p (%s) - the overlay submits on it while the proxy presents (overlay queue %p%s)", (void*)q,
             ModuleOf(*(void**)q).c_str(), (void*)g_ctx.q, (void*)q == (void*)g_ctx.q ? ", same" : ", different");
}

ID3D12CommandQueue* ProxyQueueFor(ID3D12Device* dev) {
    ID3D12CommandQueue* q = nullptr;
    AcquireSRWLockShared(&g_proxyQLock);
    if (g_proxyQ) {
        q = g_proxyQ;
        q->AddRef();
    }
    ReleaseSRWLockShared(&g_proxyQLock);
    if (!q) return nullptr;
    ID3D12Device* qd = nullptr;
    const bool same = SUCCEEDED(q->GetDevice(IID_PPV_ARGS(&qd))) && qd == dev;
    if (qd) qd->Release();
    if (!same) {
        static bool logged = false;
        if (!logged) {
            logged = true;
            OLOG("FG proxy game queue %p is on another device - the overlay keeps its own queue", (void*)q);
        }
        q->Release();
        return nullptr;
    }
    return q;
}

bool DrawFrame(Ctx& c, int64_t now) {
    const UINT idx = c.sc3->GetCurrentBackBufferIndex();
    ID3D12Resource* bb = nullptr;
    if (FAILED(c.sc->GetBuffer(idx, IID_PPV_ARGS(&bb))) || !bb) {
        OLOG("GetBuffer(%u) failed - overlay off for this swapchain", idx);
        c.ok = false;
        return false;
    }
    const D3D12_RESOURCE_DESC bd = bb->GetDesc();
    const UINT W = (UINT)bd.Width, H = bd.Height;
    perfsnap::NoteBackBuffer(W, H);  // #97638 report: output resolution
    bool drawn = false;
    do {
        if (W < 64 || H < 64) break;
        if (!EnsurePso(c, bd.Format)) { c.ok = false; break; }
        BuildOverlay(W, H, now);
        int nOverlay = g_n;  // quads [0, nOverlay) are the overlay's; the external layers' follow
        BuildLayers(W, H);
        if (g_n == 0) break;
        const int slot = (int)(c.frame % kRing);
        if (c.fence->GetCompletedValue() < c.slotVal[slot]) {
            if (FAILED(c.fence->SetEventOnCompletion(c.slotVal[slot], c.ev)) ||
                WaitForSingleObject(c.ev, 50) != WAIT_OBJECT_0) {
                ++g_st.skips;  // GPU far behind: skip the overlay this frame rather than stall the presenter
                break;
            }
        }
        const UINT64 off = kFontCb + (UINT64)slot * kSlotBytes;
        memcpy(c.mapped + off, g_inst, (size_t)g_n * kInstBytes);
        if (FAILED(c.alloc[slot]->Reset()) || FAILED(c.cl->Reset(c.alloc[slot], c.pso))) {
            OLOG("command allocator/list reset failed - overlay off");
            c.ok = false;
            break;
        }
        D3D12_RESOURCE_BARRIER br{};
        br.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        br.Transition.pResource = bb;
        br.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        br.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
        br.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        c.cl->ResourceBarrier(1, &br);
        for (int i = 0; i < 2; ++i)  // staging buffers of finished atlas uploads
            if (c.texUp[i] && c.fence->GetCompletedValue() >= c.texUpVal[i]) SafeRelease(c.texUp[i]);
        for (int i = 0; i < kLayers; ++i) {  // external layers: upload a new image (read under the lock; skipped while the caller writes)
            if (g_layerInst[i] < 0) continue;
            bool ok = false;
            if (TryAcquireSRWLockShared(&g_layerLock)) {
                const ExtLayer& L = g_layer[i];
                if (L.px && L.w > 0 && L.h > 0) ok = UpdateLayer(c, i, L);
                ReleaseSRWLockShared(&g_layerLock);
            } else {
                ok = c.lready[i];
            }
            if (!ok) g_layerInst[i] = -1;
        }
        if (g_padSkin >= 0 && g_nPad > g_nMain && !EnsurePadTexture(c, g_padSkin)) {
            // no atlas on the GPU: drop the pad group (the menu quads after it move down)
            const int drop = g_nPad - g_nMain;
            memmove(c.mapped + off + (size_t)g_nMain * kInstBytes, c.mapped + off + (size_t)g_nPad * kInstBytes,
                    (size_t)(g_n - g_nPad) * kInstBytes);
            g_n -= drop;
            g_nPad = g_nMain;
            g_nRush -= drop;
            g_padSkin = -1;
            nOverlay -= drop;
            for (int i = 0; i < kLayers; ++i)
                if (g_layerInst[i] >= 0) g_layerInst[i] -= drop;
        }
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = c.rtv->GetCPUDescriptorHandleForHeapStart();
        rtv.ptr += (SIZE_T)slot * c.rtvInc;
        c.dev->CreateRenderTargetView(bb, nullptr, rtv);
        c.cl->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
        D3D12_VIEWPORT vp{0, 0, (float)W, (float)H, 0, 1};
        D3D12_RECT sr{0, 0, (LONG)W, (LONG)H};
        c.cl->RSSetViewports(1, &vp);
        c.cl->RSSetScissorRects(1, &sr);
        c.cl->SetGraphicsRootSignature(c.rs);
        const D3D12_GPU_VIRTUAL_ADDRESS va = c.upload->GetGPUVirtualAddress();
        c.cl->SetGraphicsRootConstantBufferView(0, va);
        c.cl->SetDescriptorHeaps(1, &c.srv);
        D3D12_GPU_DESCRIPTOR_HANDLE th = c.srv->GetGPUDescriptorHandleForHeapStart();
        if (g_padSkin >= 0 && c.tex[g_padSkin]) th.ptr += (UINT64)(1 + g_padSkin) * c.srvInc;
        c.cl->SetGraphicsRootDescriptorTable(2, th);
        float bright = 1.0f;
        if (bd.Format == DXGI_FORMAT_R16G16B16A16_FLOAT) bright = 2.5f;  // scRGB: 1.0 = 80 nits
        else if (bd.Format == DXGI_FORMAT_R10G10B10A2_UNORM && g_colorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020)
            bright = 0.55f;  // HDR10 PQ: keep text near 150-200 nits instead of 10000
        // the pixel shader derives font texels from one scale constant, so the counter and the menu are two draws
        float consts[4] = {1.0f / W, 1.0f / H, CounterScaleImpl(W, H), bright * g_cfg.brightness};
        c.cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        D3D12_VERTEX_BUFFER_VIEW vbv{va + off, (UINT)g_n * kInstBytes, kInstBytes};
        c.cl->IASetVertexBuffers(0, 1, &vbv);
        const bool rushAbove = g_rushAboveFade;  // 2.0.16-test6: the Boss Rush end card goes over the fade (drawn after the main group)
        for (int i = 0; i < kLayers; ++i) {  // external layers first: under the fade, the FPS counter and the mod menu
            if (g_layerInst[i] < 0 || (i == kRushLayer && rushAbove)) continue;
            D3D12_GPU_DESCRIPTOR_HANDLE lh = c.srv->GetGPUDescriptorHandleForHeapStart();
            lh.ptr += (UINT64)(3 + i) * c.srvInc;
            c.cl->SetGraphicsRootDescriptorTable(2, lh);
            c.cl->SetGraphicsRoot32BitConstants(1, 4, consts, 0);
            c.cl->DrawInstanced(4, 1, 0, (UINT)g_layerInst[i]);
        }
        c.cl->SetGraphicsRootDescriptorTable(2, th);
        if (g_nMain > 0) {
            c.cl->SetGraphicsRoot32BitConstants(1, 4, consts, 0);
            c.cl->DrawInstanced(4, (UINT)g_nMain, 0, 0);
        }
        if (rushAbove && g_layerInst[kRushLayer] >= 0) {  // over the fade quad (the first main quad) and the FPS counter, under the mod menu
            D3D12_GPU_DESCRIPTOR_HANDLE lh = c.srv->GetGPUDescriptorHandleForHeapStart();
            lh.ptr += (UINT64)(3 + kRushLayer) * c.srvInc;
            c.cl->SetGraphicsRootDescriptorTable(2, lh);
            c.cl->SetGraphicsRoot32BitConstants(1, 4, consts, 0);
            c.cl->DrawInstanced(4, 1, 0, (UINT)g_layerInst[kRushLayer]);
            c.cl->SetGraphicsRootDescriptorTable(2, th);
        }
        if (g_nPad > g_nMain) {
            consts[2] = g_padScale;
            c.cl->SetGraphicsRoot32BitConstants(1, 4, consts, 0);
            c.cl->DrawInstanced(4, (UINT)(g_nPad - g_nMain), 0, (UINT)g_nMain);
        }
        if (g_nRush > g_nPad) {  // Boss Rush HUD (osd/rushhud.h)
            consts[2] = g_rushScale;
            c.cl->SetGraphicsRoot32BitConstants(1, 4, consts, 0);
            c.cl->DrawInstanced(4, (UINT)(g_nRush - g_nPad), 0, (UINT)g_nPad);
        }
        if (nOverlay > g_nRush) {
            consts[2] = g_menuScale;
            c.cl->SetGraphicsRoot32BitConstants(1, 4, consts, 0);
            c.cl->DrawInstanced(4, (UINT)(nOverlay - g_nRush), 0, (UINT)g_nRush);
        }
        std::swap(br.Transition.StateBefore, br.Transition.StateAfter);
        c.cl->ResourceBarrier(1, &br);
        if (FAILED(c.cl->Close())) {
            OLOG("command list Close failed - overlay off");
            c.ok = false;
            break;
        }
        ID3D12CommandList* lists[1] = {c.cl};
        // #172772: inside the FG proxy's Present submit on the proxy's game queue (ordered before the presenter's copy)
        ID3D12CommandQueue* pq = t_inProxyCall ? ProxyQueueFor(c.dev) : nullptr;
        ID3D12CommandQueue* sq = pq ? pq : c.q;
        sq->ExecuteCommandLists(1, lists);
        const HRESULT shr = sq->Signal(c.fence, ++c.fenceVal);
        if (pq) pq->Release();
        if (FAILED(shr)) {
            OLOG("queue Signal failed (device removed?) - overlay off");
            c.ok = false;
            break;
        }
        c.slotVal[slot] = c.fenceVal;
        ++c.frame;
        drawn = true;
    } while (false);
    bb->Release();
    return drawn;
}
