// present_hooks_test.c - the hooks of the real present.c on fake D3D12 / DXGI objects (present_world.h) where a whole session
// (present_sites_test.c) does not go: arguments and results that must pass unchanged, a refused rewrite, the call trace, no back buffer,
// a fault in the site, a swapchain that names no queue, two threads at once, nobody asking for the hooks.
#include "present_world.h"
static void NapSleep(DWORD ms);
#define Sleep NapSleep
static uint8_t* g_image;  // stands in for the game's exe
static HMODULE ExeModule(const wchar_t* n) { return !n && g_image ? (HMODULE)g_image : FkModule(n); }
#define GetModuleHandleW ExeModule
#define LoadLibraryW FkLoad
#define GetProcAddress FkProc
#define PR_RELEASE_WAIT_MS 300
#include "../present.c"
#undef Sleep
#include "present_drive.h"

static int g_wrong;
#define CHECK(c) do { if (!(c)) { ++g_wrong; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

// ---- one client that counts ----
static struct { int frames, draws, presented, lost, installed; HRESULT hr; uint32_t flags; } g_n;
static int32_t Client(void* x, const N3PrFrame* f) {
    (void)x;
    switch (f->stage) {
        case N3PR_ST_INSTALLED: g_n.installed += f->result ? 1 : 100; break;
        case N3PR_ST_CONTEXT_LOST: ++g_n.lost; break;
        case N3PR_ST_FRAME: ++g_n.frames; g_n.flags = f->flags; break;
        case N3PR_ST_DRAW: ++g_n.draws; return 1;
        case N3PR_ST_PRESENTED: ++g_n.presented; g_n.hr = f->result; break;
    }
    return 0;
}
static int32_t AddClient(void) {
    N3PrFrameClient c = {sizeof c};
    c.fn = Client;
    c.stages = 0x1FF;
    c.flags = N3PR_CF_HOOK;
    return PrFrameAdd(&c, "Test");
}
static int g_naps;
static void (*g_nap)(void);
static void NapSleep(DWORD ms) {  // the install thread's waits: the engine renders meanwhile, the third long one brings the first client
    if (g_nap) {
        g_nap();
        return;
    }
    if (ms != 1000) {
        *(uint32_t*)(g_dGame + 0x618) += 10;
        return;
    }
    CHECK(g_vtChain[8] == (void*)W_Present && !g_hook);  // nothing is hooked before
    if (++g_naps == 3) AddClient();
}

// ---- DXGI ----
static struct { int calls; Obj* sc; UINT sync[4], flags[4]; const void* p; HRESULT hr[4]; } g_dx;
static HRESULT DxPresent(Obj* sc, UINT s, UINT f) {
    const int i = g_dx.calls++ & 3;
    g_dx.sc = sc;
    g_dx.sync[i] = s;
    g_dx.flags[i] = f;
    return g_dx.hr[i];
}
static HRESULT DxPresent1(Obj* sc, UINT s, UINT f, const void* p) { g_dx.p = p; return DxPresent(sc, s, f); }
static int g_rw, g_refused;
static int32_t Rewrite(void* x, void* sc, uint32_t* s, uint32_t* f, const void* caller, int32_t role) {
    (void)x; (void)sc; (void)role;
    CHECK(caller != NULL);
    *s = 0;  // what a filter that returns 0 wrote does not count
    *f = 0x200;
    return g_rw;
}
static void Refused(void* x, void* sc, int32_t hr) { (void)x; (void)sc; CHECK((uint32_t)hr == 0x887A0001u); ++g_refused; }

static HRESULT Go(Obj* sc, UINT s, UINT f) { g_dx.calls = 0; return ((PresentFnW)sc->vt[8])(sc, s, f); }
static void Passing(void) {
    static const DXGI_PRESENT_PARAMETERS params = {0};
    g_dx.hr[0] = 0x087A0001;  // DXGI_STATUS_OCCLUDED is neither made a success nor a failure
    CHECK(Go(&O_scA, 1, 2) == 0x087A0001 && g_dx.calls == 1 && g_dx.sync[0] == 1 && g_dx.flags[0] == 2 && g_dx.sc == &O_scA);
    CHECK(g_n.presented == 1 && g_n.hr == 0x087A0001 && g_n.frames == 1 && g_n.draws == 1);
    g_dx.calls = 0;
    CHECK(((Present1FnW)O_scA.vt[22])(&O_scA, 1, 0, &params) == 0x087A0001 && g_dx.p == &params && g_dx.calls == 1);
    g_dx.hr[0] = (HRESULT)0x887A0001;  // DXGI's own refusal of the game's arguments is not tried again
    CHECK(Go(&O_scA, 1, 0) == (HRESULT)0x887A0001 && g_dx.calls == 1 && !g_refused);
    g_rw = 1;
    CHECK(Go(&O_scA, 1, 0) == 0 && g_dx.calls == 2 && g_refused == 1);  // a refused rewrite: once more, as the game wanted it
    CHECK(g_dx.sync[0] == 0 && g_dx.flags[0] == 0x200 && g_dx.sync[1] == 1 && g_dx.flags[1] == 0);
    g_dx.hr[1] = (HRESULT)0x887A0001;
    CHECK(Go(&O_scA, 1, 0) == (HRESULT)0x887A0001 && g_dx.calls == 2 && g_refused == 2);  // and never a third time
    g_dx.hr[0] = (HRESULT)0x887A0005;  // another failure is not a refusal
    CHECK(Go(&O_scA, 1, 0) == (HRESULT)0x887A0005 && g_dx.calls == 1 && g_refused == 2);
    g_rw = 0;
    memset(g_dx.hr, 0, sizeof g_dx.hr);
}

// ---- the call trace ----
static char g_tr[64];
static void TrPut(char c) { const size_t n = strlen(g_tr); if (n + 1 < sizeof g_tr) g_tr[n] = c; }
static void TrBegin(void* x, N3PrCallBuf* c, void* sc, uint32_t m, uint32_t s, uint32_t f, uint32_t d, const void* t, const void* ra, const void* p) {
    (void)x; (void)c; (void)sc; (void)s; (void)f; (void)p;
    CHECK(d == 1 && ra && t == (m == N3PR_M_PRESENT ? (void*)DxPresent : (void*)DxPresent1));
    TrPut('B');
}
static void TrMark(void* x, N3PrCallBuf* c, uint32_t stage, uint32_t s, uint32_t f) { (void)x; (void)c; (void)s; (void)f; TrPut((char)('0' + stage)); }
static void TrResult(void* x, N3PrCallBuf* c, int32_t hr, void* sc) { (void)x; (void)c; (void)hr; (void)sc; TrPut('R'); }
static void TrEnd(void* x, N3PrCallBuf* c) { (void)x; (void)c; TrPut('E'); }
static void TrNote(void* x, uint32_t m, uint32_t s, const void* o, const void* t, int32_t hr, int32_t h, uint64_t e) {
    (void)x; (void)m; (void)s; (void)o; (void)t; (void)hr; (void)h; (void)e;
}
static void Trace(void) {
    static volatile long gate = 1;
    N3PrTrace t = {0};
    const int frames = g_n.frames;
    t.gate = &gate;
    t.begin = TrBegin;
    t.mark = TrMark;
    t.result = TrResult;
    t.end = TrEnd;
    t.note = TrNote;
    CHECK(PrTraceSet(&t, "Test") == 1);
    g_rw = 1;
    g_dx.hr[0] = (HRESULT)0x887A0001;
    Go(&O_scA, 1, 0);
    CHECK(!strcmp(g_tr, "B234R6RE"));  // overlay, filter, original, its result, retry, its result, end
    g_trace.passthrough = 1;
    memset(g_tr, 0, sizeof g_tr);
    g_dx.hr[0] = 0;
    Go(&O_scA, 1, 0);
    CHECK(!strcmp(g_tr, "B234RE") && g_dx.sync[0] == 1 && g_n.frames == frames + 1);  // passthrough: no stages, no filters
    gate = 0;
    g_rw = 0;
}

// ---- contexts ----
static int g_chainNoBuffer;
static HRESULT ChainBuffer(void* o, UINT i, const void* iid, void** pp) { return g_chainNoBuffer ? E_FAIL : W_Buffer(o, i, iid, pp); }
static HRESULT BadQi(Obj* o, const void* iid, void** pp) { (void)o; (void)iid; (void)pp; return *(volatile HRESULT*)16; }

static void NoBuffer(void) {
    const int frames = g_n.frames, draws = g_n.draws;
    g_chainNoBuffer = 1;
    Go(&O_scA, 1, 0);
    g_chainNoBuffer = 0;
    Go(&O_scA, 1, 0);
    CHECK(g_n.frames == frames + 2 && g_n.draws == draws);  // the frame's other stages go on without a picture to draw on
}
static HANDLE g_held, g_let;
static DWORD WINAPI Holder(LPVOID x) {
    (void)x;
    AcquireSRWLockExclusive(&g_frameLock);
    SetEvent(g_held);
    WaitForSingleObject(g_let, INFINITE);
    ReleaseSRWLockExclusive(&g_frameLock);
    return 0;
}
static void TwoThreads(void) {
    const int frames = g_n.frames, presented = g_n.presented;
    HANDLE t;
    int64_t t0, us;
    g_held = CreateEventW(0, FALSE, FALSE, 0);
    g_let = CreateEventW(0, FALSE, FALSE, 0);
    t = CreateThread(0, 0, Holder, 0, 0, 0);
    WaitForSingleObject(g_held, INFINITE);
    Go(&O_scA, 1, 0);
    CHECK(g_dx.calls == 1 && g_n.frames == frames && g_n.presented == presented + 1);  // just presents, and is still counted
    // the frame-generation presenter waits for its picture, but not for ever
    t_thr.role = N3PR_FF_FSR;
    t0 = Qpc();
    InterlockedExchange64(&g_proxyTickAt, t0);
    Go(&O_scB, 0, 0);
    us = (Qpc() - t0) * 1000000 / g_freq;
    CHECK(g_dx.calls == 1 && us >= PR_DRAW_WAIT_MS * 1000 && us < 2000000);
    t_thr.role = 0;
    g_proxyTickAt = 0;
    SetEvent(g_let);
    WaitForSingleObject(t, INFINITE);
}
static void NoQueue(void) {  // a swapchain that names no queue, and the game submits nothing: it waits, however long that takes
    const int lost = g_n.lost, frames = g_n.frames;
    g_curLast = 0;
    g_anyQ = NULL;
    t_site.own = NULL;
    for (int i = 0; i < 700; ++i) Go(&O_scC, 1, 0);
    CHECK(g_n.lost == lost + 1 && g_n.frames == frames && !IsBad((IDXGISwapChain*)&O_scC));
    GameEcl(&O_gq, 0, 0);  // now one is seen
    Go(&O_scC, 1, 0);
    CHECK(g_n.frames == frames + 1 && (g_n.flags & N3PR_FF_QUEUE_CAPTURED));
    g_curLast = 0;
    Go(&O_scA, 1, 0);  // back, but its first frame asks for the queue of a new time: this one is named
    CHECK(g_n.frames == frames + 2 && !(g_n.flags & N3PR_FF_QUEUE_CAPTURED));
    g_curLast = 0;
    for (int i = 0; i < 700; ++i) {  // the game submits, but never on a DIRECT queue: given up after 600 frames
        GameEcl(&O_cq, 0, 0);
        Go(&O_scC, 1, 0);
    }
    CHECK(IsBad((IDXGISwapChain*)&O_scC) && !g_siteOff);
    Go(&O_scA, 1, 0);  // and does not hold up the next one
    CHECK(g_n.frames == frames + 3);
}
// ---- notices that come once: a client that is busy just then gets them later ----
static struct { char seq[200]; uint32_t hold; HANDLE in, out; void* queue; uint64_t context, lost; } g_nt;
static int32_t Notice(void* x, const N3PrFrame* f) {
    const char c = f->stage == N3PR_ST_INSTALLED ? 'I' : f->stage == N3PR_ST_CONTEXT ? 'C' : f->stage == N3PR_ST_CONTEXT_LOST ? 'L'
                   : f->stage == N3PR_ST_FRAME ? 'f' : 'd';
    const size_t n = strlen(g_nt.seq);
    (void)x;
    if (n + 1 < sizeof g_nt.seq) g_nt.seq[n] = c;
    if (c == 'I') CHECK(f->result == 1);
    if (c == 'C') { CHECK(f->device && f->queue && f->swapchain && !f->back_buffer && !f->call); g_nt.context = f->context; }
    if (c == 'L') g_nt.lost = f->context;
    if (c == 'd') g_nt.queue = f->queue;
    if (f->stage == g_nt.hold) {
        g_nt.hold = 0;
        SetEvent(g_nt.in);
        WaitForSingleObject(g_nt.out, INFINITE);
    }
    return 0;
}
static int32_t AddNotice(uint32_t stages, volatile long* gate) {
    N3PrFrameClient c = {sizeof c};
    c.fn = Notice;
    c.stages = stages;
    c.gate = gate;
    memset(g_nt.seq, 0, sizeof g_nt.seq);
    return PrFrameAdd(&c, "Notice");
}
#define SEQ(s) (!strcmp(g_nt.seq, s) ? (memset(g_nt.seq, 0, sizeof g_nt.seq), 1) : (printf("  got %s, want %s\n", g_nt.seq, s), memset(g_nt.seq, 0, sizeof g_nt.seq), 0))
static DWORD WINAPI Presents(LPVOID x) { (void)x; ((PresentFnW)O_scA.vt[8])(&O_scA, 1, 0); return 0; }
static DWORD WINAPI Installed(LPVOID x) { (void)x; PrInstalled(1); return 0; }
static void Join(HANDLE t) { WaitForSingleObject(t, INFINITE); CloseHandle(t); }
static HANDLE Held(uint32_t stage, LPTHREAD_START_ROUTINE fn) {  // fn's thread is inside that stage of the client
    HANDLE t;
    g_nt.hold = stage;
    t = CreateThread(0, 0, fn, 0, 0, 0);
    WaitForSingleObject(g_nt.in, INFINITE);
    return t;
}
static void Notices(void) {
    static volatile long gate = 0;
    const uint32_t all = N3PR_ST_INSTALLED | N3PR_ST_CONTEXT | N3PR_ST_CONTEXT_LOST | N3PR_ST_FRAME | N3PR_ST_DRAW;
    HANDLE t, t2;
    int32_t h;
    uint64_t was;
    g_nt.in = CreateEventW(0, FALSE, FALSE, 0);
    g_nt.out = CreateEventW(0, FALSE, FALSE, 0);
    Go(&O_scA, 1, 0);
    // the first picture is being drawn while the hooks are announced; the drawing takes longer than anybody waits
    InterlockedExchange(&g_hook, 0);
    h = AddNotice(all, NULL);
    CHECK(h);
    t = Held(N3PR_ST_DRAW, Presents);
    CHECK(SEQ("Cfd"));  // it came after the context was made: told of it all the same
    PrInstalled(1);
    CHECK(SEQ(""));
    SetEvent(g_nt.out);
    Join(t);
    CHECK(SEQ("I"));
    // a short drawing: the install thread waits and tells it itself
    g_fr[h - 1].told = 0;
    t = Held(N3PR_ST_DRAW, Presents);
    t2 = CreateThread(0, 0, Installed, 0, 0, 0);
    Sleep(50);
    SetEvent(g_nt.out);
    Join(t);
    Join(t2);
    Go(&O_scA, 1, 0);
    CHECK(SEQ("fdIfd"));
    // a context changes while the client is still busy with the announcement: the old one lost, then the new one, before any frame of it
    was = g_nt.context;
    g_fr[h - 1].told = 0;
    t = Held(N3PR_ST_INSTALLED, Installed);
    O_scA.queue = &O_dq;
    Go(&O_scA, 1, 0);
    CHECK(SEQ("I"));
    SetEvent(g_nt.out);
    Join(t);
    Go(&O_scA, 1, 0);
    CHECK(SEQ("LCfd") && g_nt.lost == was && g_nt.context > was && g_nt.queue == &O_dq);
    O_scA.queue = &O_gq;
    Go(&O_scA, 1, 0);
    CHECK(SEQ("LCfd") && g_nt.queue == &O_gq);
    g_fr[h - 1].c.off = 1;
    // no stage of every frame, and switched off by its gate when both came
    h = AddNotice(N3PR_ST_INSTALLED | N3PR_ST_CONTEXT, &gate);
    Go(&O_scA, 1, 0);
    CHECK(SEQ(""));
    gate = 1;
    Go(&O_scA, 1, 0);
    Go(&O_scA, 1, 0);
    CHECK(SEQ("IC"));
    g_fr[h - 1].c.off = 1;
}
static void Presenter(Obj* sc) {  // one Present of the frame-generation presenter, while the game's proxy runs
    t_thr.role = N3PR_FF_FSR;
    InterlockedExchange64(&g_proxyTickAt, Qpc());
    Go(sc, 0, 0);
    t_thr.role = 0;
    g_proxyTickAt = 0;
}
static void NewChainOldAddress(void) {
    const int32_t h = AddNotice(N3PR_ST_CONTEXT | N3PR_ST_CONTEXT_LOST | N3PR_ST_DRAW, NULL);
    Go(&O_scA, 1, 0);
    CHECK(SEQ("Cd"));
    Presenter(&O_scB);
    Presenter(&O_scB);
    CHECK(SEQ("Cdd") && g_nt.queue == &O_fq);
    O_scB.queue = &O_dq;  // released, and the next swapchain got its address
    Presenter(&O_scB);
    CHECK(SEQ("LCd") && g_nt.queue == &O_dq);
    // one that names no queue: the presenter's own, but none from before the game changed its swapchain
    O_scB.queue = NULL;
    t_site.own = (ID3D12CommandQueue*)&O_fq;
    t_site.own_epoch = g_epoch;
    Presenter(&O_scB);
    CHECK(SEQ("LCd") && g_nt.queue == &O_fq);
    InterlockedIncrement(&g_epoch);
    Presenter(&O_scB);
    CHECK(SEQ("L"));
    t_site.own_epoch = g_epoch;
    Presenter(&O_scB);
    CHECK(SEQ("Cd"));
    O_scB.queue = &O_dq;  // now one that names another queue
    t_site.own = NULL;
    Presenter(&O_scB);
    CHECK(SEQ("LCd") && g_nt.queue == &O_dq);
    O_scB.queue = &O_fq;
    g_fgDrawAt = 0;
    g_fr[h - 1].c.off = 1;
}
// XeSS-FG: of the two frames shown per real one, the proxy presents one itself, inside its Present on the game's thread, and its presenter
// thread the other, both on the same swapchain. Each has to be drawn once (the overlay stood on every second frame only).
static HRESULT W_Count(Obj* o, UINT* n) { (void)o; *n = (UINT)77; return S_OK; }
static void BothThreads(void) {
    const int32_t h = AddNotice(N3PR_ST_DRAW, NULL);
    int64_t shown, drawn;
    void* const own = (void*)g_origProxy;
    g_proxyNested = 1;
    g_fgDrawAt = 0;
    g_origProxy = (PrPresentFn)W_ProxyPresent;
    SLOT(g_vtProxy, 17, W_Count);
    HkProxyPresent((IDXGISwapChain*)&O_scP, 1, 0);  // the game presents the proxy from now on
    memset(g_nt.seq, 0, sizeof g_nt.seq);
    GameEcl(&O_gq, 0, 0);
    HkProxyPresent((IDXGISwapChain*)&O_scP, 1, 0);
    CHECK(SEQ("d") && g_nt.queue != &O_fq);  // no presenter yet: on the game's frame, and not again on the way to DXGI
    shown = g_fgn.presents;
    drawn = g_fgn.drawn;
    Presenter(&O_scB);
    CHECK(SEQ("d") && g_nt.queue == &O_fq);
    for (int i = 0; i < 3; ++i) {
        g_nt.queue = NULL;
        HkProxyPresent((IDXGISwapChain*)&O_scP, 1, 0);
        CHECK(SEQ("d") && g_nt.queue == &O_fq && g_dx.sc == &O_scB);  // the proxy's own frame, on the swapchain's queue
        Presenter(&O_scB);
        CHECK(SEQ("d") && g_nt.queue == &O_fq);
    }
    CHECK(g_fgn.presents - shown == 7 && g_fgn.drawn - drawn == 7);
    CHECK(g_shown.sc == (void*)&O_scP && g_shown.n == 77);  // the proxy's own count of what it put on the screen
    O_scB.queue = &O_dq;  // another swapchain at that address: the presenter has to see it first
    HkProxyPresent((IDXGISwapChain*)&O_scP, 1, 0);
    CHECK(SEQ(""));
    O_scB.queue = &O_fq;
    InterlockedExchange64(&g_fgDrawAt, Qpc() - g_freq / 5);  // the presenter has stopped: the game's drawing again, once
    HkProxyPresent((IDXGISwapChain*)&O_scP, 1, 0);
    CHECK(SEQ("d") && g_nt.queue != &O_fq);
    g_proxyNested = 0;
    g_fgDrawAt = 0;
    g_proxyTickAt = 0;
    g_origProxy = (PrPresentFn)own;
    g_fr[h - 1].c.off = 1;
}

// ---- DXGI's own function patched by an overlay that comes back to the hook ----
// mov [rsp+10h],rbx; push rdi; sub rsp,20h; mov eax,1234h; add rsp,20h; pop rdi; ret
#pragma section(".ptest", read, execute)
__declspec(allocate(".ptest")) const uint8_t kDxgi[64] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0xB8, 0x34, 0x12, 0, 0, 0x48, 0x83, 0xC4, 0x20, 0x5F, 0xC3};
static int g_back;
static HRESULT STDMETHODCALLTYPE ComesBack(IDXGISwapChain* sc, UINT s, UINT f) { ++g_back; return HkPresent(sc, s, f); }
static void PatchedDxgi(void) {
    void* const orig = (void*)g_origPresent;
    void* const real = (void*)g_realPresent;
    uint8_t* const fn = (uint8_t*)(uintptr_t)kDxgi;
    const int64_t d = (const uint8_t*)(void*)ComesBack - (fn + 5);
    const int32_t rel = (int32_t)d;
    const uint32_t drops = (uint32_t)g_loopDrop;
    DWORD old;
    CHECK(CleanMake(fn) == fn);  // not patched: itself
    VirtualProtect(fn, 64, PAGE_EXECUTE_READWRITE, &old);
    fn[0] = 0xE9;
    memcpy(fn + 1, &rel, 4);
    g_origPresent = g_realPresent = (PrPresentFn)(void*)fn;
    for (int i = 1; i <= 3; ++i) CHECK(Go(&O_scA, 1, 0) == 0x1234 && g_back == i * (PR_LOOP_DEPTH - 1));  // DXGI's function did run, every time
    CHECK((uint32_t)g_loopDrop == drops);
    g_origPresent = (PrPresentFn)orig;
    g_realPresent = (PrPresentFn)real;
}
static void Search(void) {  // a pattern this program does not have, asked for 40 times in 10 s of loading
    uint8_t* const* const was = g_gamePtr;
    const int32_t n = g_searches;
    g_gamePtr = NULL;
    for (uint32_t ms = 100000; ms < 110000; ms += 250) CHECK(!GameFind(ms));
    CHECK(g_searches - n == 2);
    g_gamePtr = was;
}
static void** g_slotPage;
static volatile LONG g_slotDone;
static DWORD WINAPI PatchIt(LPVOID x) {
    void* orig = NULL;
    (void)x;
    CHECK(PatchSlot(g_slotPage, (void*)HkPresent, &orig, "test") && orig == (void*)DxPresent);
    InterlockedExchange(&g_slotDone, 1);
    return 0;
}
static void OnePatcher(void) {  // another module is patching: the slot's page stays locked and unchanged until it is done
    MEMORY_BASIC_INFORMATION m;
    HANDLE guard, t;
    DWORD old;
    g_slotPage = VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    *g_slotPage = (void*)DxPresent;
    VirtualProtect(g_slotPage, 4096, PAGE_READONLY, &old);
    guard = N3FreezeEnter(1000);
    t = CreateThread(0, 0, PatchIt, 0, 0, 0);
    WaitForSingleObject(t, 200);
    VirtualQuery(g_slotPage, &m, sizeof m);
    CHECK(guard && !g_slotDone && m.Protect == PAGE_READONLY && *g_slotPage == (void*)DxPresent);
    N3FreezeLeave(guard);
    Join(t);
    VirtualQuery(g_slotPage, &m, sizeof m);
    CHECK(g_slotDone && m.Protect == PAGE_READONLY && *g_slotPage == (void*)HkPresent);
    guard = N3FreezeEnter(0);
    CHECK(guard);  // given back
    N3FreezeLeave(guard);
}
static int g_lateNaps, g_unpackAt;
static void Unpack(void) {  // the game's code becomes readable at one of the waits
    uint8_t* at = g_image + 0x1000;
    if (++g_lateNaps != g_unpackAt) return;
    for (int i = 0; i < PGS_N; ++i, at += 0x100) {
        PrPat p;
        PatParse(kPrSites[i].pat, &p);
        memcpy(at, p.b, (size_t)p.n);
    }
    g_image[0x1100 + 3] = 0x18;  // frames: G+618h
    g_image[0x1100 + 4] = 0x06;
}
static void Late(void) {  // the patterns are there only after the hooks went in
    uint8_t* const* const game = g_gamePtr;
    uint8_t* const* const gfx = g_gfxPtr;
    const uint32_t chain = g_chainOff;
    uint32_t ticks = 0;
    IMAGE_NT_HEADERS* nt;
    IMAGE_SECTION_HEADER* s;
    g_image = VirtualAlloc(NULL, 0x3000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    ((IMAGE_DOS_HEADER*)g_image)->e_lfanew = 0x80;
    nt = (IMAGE_NT_HEADERS*)(g_image + 0x80);
    nt->FileHeader.NumberOfSections = 1;
    nt->FileHeader.SizeOfOptionalHeader = sizeof nt->OptionalHeader;
    s = IMAGE_FIRST_SECTION(nt);
    s->VirtualAddress = 0x1000;
    s->Misc.VirtualSize = 0x1000;
    s->Characteristics = IMAGE_SCN_MEM_EXECUTE;
    memset((void*)g_at, 0, sizeof g_at);
    g_gamePtr = NULL;
    g_gfxPtr = NULL;
    g_nap = Unpack;
    g_unpackAt = 0;
    GameFindLate(GetTickCount());
    CHECK(g_lateNaps == 60 && !g_gamePtr && !g_gfxPtr && !GameTicks(&ticks));  // never there: given up after a minute
    g_lateNaps = 0;
    g_unpackAt = 20;
    GameFindLate(GetTickCount());
    CHECK(g_lateNaps == 20 && g_gamePtr == (void*)(g_image + 0x1007) && g_gfxPtr && g_framesOff == 0x618);
    GameFindLate(GetTickCount());
    CHECK(g_lateNaps == 20);  // nothing missing: no wait
    *(void**)(g_image + 0x1007) = g_dGame;
    *(uint32_t*)(g_dGame + 0x618) = 77;
    CHECK(GameTicks(&ticks) && ticks == 77);
    g_nap = NULL;
    g_image = NULL;
    g_gamePtr = game;
    g_gfxPtr = gfx;
    g_chainOff = chain;
}
// The game quits: its main thread releases the frame-generation swapchain while the present thread is still inside its Present, which
// waits for a frame first and then uses the swapchain below (XeSS-FG: the crash at Quit Game).
static struct { HANDLE in, on; Obj* volatile below; int released, dead, inside; } g_quit;
static __declspec(thread) int t_last;  // this thread gives the last reference back (the site's own Release pairs with its QueryInterface)
static ULONG GiveBack(Obj* sc) {
    ULONG left;
    t_last = 1;
    left = ((ULONG(*)(Obj*))sc->vt[2])(sc);
    t_last = 0;
    return left;
}
static HRESULT SlowPresent(Obj* sc, UINT s, UINT f) {
    (void)s; (void)f;
    if (g_quit.inside) GiveBack(sc);  // a Release out of the Present itself
    SetEvent(g_quit.in);
    WaitForSingleObject(g_quit.on, 2000);
    if (!g_quit.below) ++g_quit.dead;  // the real one reads through it
    return S_OK;
}
static ULONG LastRelease(Obj* sc) {
    (void)sc;
    if (!t_last) return 1;
    ++g_quit.released;
    if (!g_quit.inside) g_quit.below = NULL;
    return 0;
}
static DWORD WINAPI PresentThread(LPVOID sc) { return (DWORD)((PresentFnW)((Obj*)sc)->vt[8])((Obj*)sc, 1, 0); }
static DWORD WINAPI FrameComes(LPVOID ms) {
    WaitForSingleObject(GetCurrentThread(), (DWORD)(uintptr_t)ms);
    return SetEvent(g_quit.on);
}
static ULONG ReleaseIn(Obj* sc, Obj* what, DWORD frame_ms, DWORD* took) {
    HANDLE t[2];
    ULONG64 t0;
    ULONG left;
    g_quit.below = &O_scB;
    t[0] = CreateThread(NULL, 0, PresentThread, sc, 0, NULL);
    WaitForSingleObject(g_quit.in, INFINITE);
    t[1] = CreateThread(NULL, 0, FrameComes, (LPVOID)(uintptr_t)frame_ms, 0, NULL);
    t0 = GetTickCount64();
    left = GiveBack(what);
    *took = (DWORD)(GetTickCount64() - t0);
    WaitForMultipleObjects(2, t, TRUE, INFINITE);
    CloseHandle(t[0]);
    CloseHandle(t[1]);
    return left;
}
static void Quit(void) {
    static Obj other;
    DWORD took;
    g_quit.in = CreateEventW(NULL, FALSE, FALSE, NULL);
    g_quit.on = CreateEventW(NULL, FALSE, FALSE, NULL);
    SLOT(g_vtProxy, 8, SlowPresent);
    SLOT(g_vtProxy, 2, LastRelease);
    DriveChain(&O_scP);
    ProbeProxy();
    CHECK(g_vtProxy[8] == (void*)HkProxyPresent && g_vtProxy[2] == (void*)HkProxyRelease && g_origProxyRelease == (PrReleaseFn)LastRelease);
    CHECK(ReleaseIn(&O_scP, &O_scP, 100, &took) == 0 && took >= 60 && g_quit.released == 1 && g_quit.dead == 0);  // after the Present
    GiveBack(&O_scP);
    CHECK(g_quit.released == 2 && !g_proxyIn);  // nobody presents: at once
    other = O_scP;
    g_quit.released = 0;
    ReleaseIn(&O_scP, &other, 200, &took);
    CHECK(took < 150 && g_quit.released == 1);  // another swapchain of the class: at once
    g_quit.dead = 0;
    g_quit.below = &O_scB;
    g_quit.inside = 1;
    SetEvent(g_quit.on);
    ((PresentFnW)O_scP.vt[8])(&O_scP, 1, 0);
    CHECK(!g_quit.dead && g_quit.released == 2 && !g_proxyIn);  // out of the Present itself: no wait for itself
    ResetEvent(g_quit.in);
    g_quit.inside = 0;
    ReleaseIn(&O_scP, &O_scP, 800, &took);
    CHECK(took >= 250 && took < 700);  // a Present that does not come back: the game goes on
    DriveChain(&O_scA);
}
static void Fault(void) {  // last: the site is off after it
    static void* vt[48];
    static Obj bad = {vt, "bad", &O_dev, &O_gq, 0};
    const int frames = g_n.frames;
    const int64_t counted = PrFrames();
    memcpy(vt, g_vtChain, sizeof vt);
    vt[0] = (void*)BadQi;
    g_curLast = 0;
    CHECK(Go(&bad, 1, 0) == 0 && g_dx.calls == 1 && g_siteOff);  // the game presents as usual
    CHECK(TryAcquireSRWLockExclusive(&g_frameLock));
    ReleaseSRWLockExclusive(&g_frameLock);
    Go(&O_scA, 1, 0);
    CHECK(g_dx.calls == 1 && g_n.frames == frames && PrFrames() == counted + 2);  // no stages; what others count goes on
}

int main(void) {
    uintptr_t lo = 0, hi = 0;
    WorldInit();
    SLOT(g_vtChain, 9, ChainBuffer);
    GameRange(&lo, &hi);
    DriveInit(lo, hi, (void*)DxPresent);
    CHECK(!PrHookWanted() && PrDelivered() == (0x1FF | N3PR_ST_SUBMIT) && !strcmp(PrSite(), "Present") && !PrSiteAttach("Other"));
    g_gamePtr = &g_dGamePtr;
    InstallThread(NULL);
    CHECK(g_naps == 3 && *(uint32_t*)(g_dGame + 0x618) == 30 && PrDelivered() == (0x1FF | N3PR_ST_SUBMIT));
    CHECK(g_n.installed == 1 && InstallHooks() && g_vtChain[8] == (void*)HkPresent);  // twice: nothing is hooked onto itself
    CHECK(g_origPresent == (PrPresentFn)W_Present && g_origEcl == (PrEclFnQ)W_Ecl);
    g_origPresent = (PrPresentFn)DxPresent;
    g_origPresent1 = (PrPresent1Fn)DxPresent1;
    PrFilterAdd(0, Rewrite, Refused, 0, 0, "Test");
    Passing();
    Trace();
    NoBuffer();
    NoQueue();
    TwoThreads();
    Notices();
    NewChainOldAddress();
    Search();
    Late();
    OnePatcher();
    BothThreads();
    PatchedDxgi();
    Quit();
    Fault();
    printf(g_wrong ? "present_hooks_test: %d wrong\n" : "present_hooks_test: all right\n", g_wrong);
    return g_wrong != 0;
}
