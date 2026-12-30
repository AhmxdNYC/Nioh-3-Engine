// present_world.h - a fake game for the Present site tests (C and C++): clock, D3D12 / DXGI objects with real vtables, threads, and
// stand-ins for what Engine Fix, the menu and Diagnostics do at each call. Every step that another module, D3D12 or DXGI can see is
// one line of text. Used by present_sites_test.c (this tool with model clients) and by tools/present_golden/osd_recorder.cpp (this tool
// with Engine Fix's real overlay and queue code), so both write the same lines for the same behaviour.
#ifndef N3_PRESENT_WORLD_H
#define N3_PRESENT_WORLD_H
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// ---- text ----
static char g_txt[1 << 20];
static size_t g_len;
static __declspec(thread) const char* t_name = "main";
static void Say(const char* fmt, ...) {
    va_list a;
    g_len += (size_t)snprintf(g_txt + g_len, sizeof g_txt - g_len, "%-6s ", t_name);
    va_start(a, fmt);
    g_len += (size_t)vsnprintf(g_txt + g_len, sizeof g_txt - g_len, fmt, a);
    va_end(a);
    g_len += (size_t)snprintf(g_txt + g_len, sizeof g_txt - g_len, "\n");
}
static void Title(const char* s) { g_len += (size_t)snprintf(g_txt + g_len, sizeof g_txt - g_len, "== %s\n", s); }

// ---- clock: 10 MHz, moved by the script and by Sleep ----
static int64_t g_now = 50000000;
static int64_t g_sleptFrom;
static void (*g_onSleep)(void);
static BOOL FkQpc(LARGE_INTEGER* t) { t->QuadPart = g_now; return TRUE; }
static BOOL FkQpf(LARGE_INTEGER* t) { t->QuadPart = 10000000; return TRUE; }
static DWORD FkTick(void) { return (DWORD)(g_now / 10000); }
static ULONGLONG FkTick64(void) { return (ULONGLONG)(g_now / 10000); }
static void FkSleep(DWORD ms) {
    g_now += (int64_t)ms * 10000;
    if (g_onSleep) g_onSleep();
}

// ---- objects ----
typedef struct Obj { void** vt; const char* name; struct Obj* device; struct Obj* queue; int type; } Obj;  // queue: what a swapchain names
static void *g_vtQueue[24], *g_vtDevice[64], *g_vtChain[48], *g_vtProxy[48], *g_vtFactory[32], *g_vtOther[96], *g_vtRes[20],
    *g_vtFence[16], *g_vtHeap[16], *g_vtBlob[8];
static Obj O_dev = {g_vtDevice, "DEV", 0, 0, 0};
static Obj O_gq = {g_vtQueue, "GQ", &O_dev, 0, 0};    // the game's DIRECT queue
static Obj O_cq = {g_vtQueue, "CQ", &O_dev, 0, 2};    // the game's COMPUTE queue
static Obj O_efq = {g_vtQueue, "EFQ", &O_dev, 0, 3};  // Engine Fix's COPY queue
static Obj O_fq = {g_vtQueue, "FQ", &O_dev, 0, 0};    // the FSR presenter's present queue
static Obj O_dq = {g_vtQueue, "DQ", &O_dev, 0, 0};    // the DLSS-G pacer's queue
static Obj O_scA = {g_vtChain, "A", &O_dev, &O_gq, 0};   // no frame generation
static Obj O_scB = {g_vtChain, "B", &O_dev, &O_fq, 0};   // under the FSR proxy
static Obj O_scC = {g_vtChain, "C", &O_dev, 0, 0};       // behind Streamline: names no queue
static Obj O_scP = {g_vtProxy, "P", &O_dev, 0, 0};       // the FSR proxy the game presents
static Obj O_ov = {g_vtOther, "OV", &O_dev, 0, 0};       // the overlay's list
static Obj O_other = {g_vtOther, "?", &O_dev, 0, 0};
static Obj O_fence = {g_vtFence, "F", &O_dev, 0, 0}, O_heap = {g_vtHeap, "H", &O_dev, 0, 0}, O_res = {g_vtRes, "BB", &O_dev, 0, 0},
           O_factory = {g_vtFactory, "FAC", 0, 0, 0}, O_blob = {g_vtBlob, "BLOB", 0, 0, 0};
static Obj O_dummyQ = {g_vtQueue, "dummyQ", &O_dev, 0, 0}, O_dummySc = {g_vtChain, "dummySC", &O_dev, &O_dummyQ, 0};
static Obj g_lists[80];  // the game's: a, b, c ... (then #26 ...)
static char g_listName[80][8];
static Obj O_cbv = {g_vtOther, "cbv", &O_dev, 0, 0}, O_um = {g_vtOther, "mirror", &O_dev, 0, 0}, O_t0 = {g_vtOther, "t0", &O_dev, 0, 0},
           O_t1 = {g_vtOther, "t1", &O_dev, 0, 0}, O_mw = {g_vtOther, "mw", &O_dev, 0, 0};
static HRESULT g_presentHr = 0;
static int g_refuse;        // DXGI refuses a Present with ALLOW_TEARING once
static int g_proxyNested;   // the proxy passes frames through: its Present calls the DXGI one on the same thread
static int g_loopPresent;   // DXGI's Present is patched by an overlay that calls back this many times more
static uint8_t g_upload[6 << 20];

static uint64_t W_Nop(void* o) { (void)o; return 0; }
static uint64_t W_One(void* o) { (void)o; return 1; }
static HRESULT W_Give(Obj* o, void** out) { *out = o; return S_OK; }
static HRESULT W_Q4(void* o, const void* d, const void* iid, void** pp) { (void)o; (void)d; (void)iid; return W_Give(&O_other, pp); }
static HRESULT W_HeapNew(void* o, const void* d, const void* iid, void** pp) { (void)o; (void)d; (void)iid; return W_Give(&O_heap, pp); }
static HRESULT W_QueueNew(void* o, const void* d, const void* iid, void** pp) { (void)o; (void)d; (void)iid; return W_Give(&O_dummyQ, pp); }
static HRESULT W_ListNew(void* o, UINT n, int t, void* a, void* p, const void* iid, void** pp) {
    (void)o; (void)n; (void)t; (void)a; (void)p; (void)iid;
    return W_Give(&O_ov, pp);
}
static HRESULT W_RsNew(void* o, UINT n, const void* b, SIZE_T l, const void* iid, void** pp) {
    (void)o; (void)n; (void)b; (void)l; (void)iid;
    return W_Give(&O_other, pp);
}
static HRESULT W_ResNew(void* o, const void* hp, int f, const void* d, int s, const void* c, const void* iid, void** pp) {
    (void)o; (void)hp; (void)f; (void)d; (void)s; (void)c; (void)iid;
    return W_Give(&O_res, pp);
}
static HRESULT W_FenceNew(void* o, UINT64 v, int f, const void* iid, void** pp) { (void)o; (void)v; (void)f; (void)iid; return W_Give(&O_fence, pp); }
static UINT W_Inc(void* o, int t) { (void)o; (void)t; return 32; }
static HRESULT W_DevOf(Obj* o, const void* iid, void** pp) { (void)iid; return W_Give(o->device, pp); }
static UINT64 W_Done(void* o) { (void)o; return ~0ull >> 1; }
static void* W_Handle(void* o, UINT64* ret) { (void)o; *ret = 0x1000; return ret; }
static UINT64 W_Va(void* o) { (void)o; return 0x10000; }
static HRESULT W_Map(void* o, UINT s, const void* r, void** pp) { (void)o; (void)s; (void)r; *pp = g_upload; return S_OK; }
static D3D12_RESOURCE_DESC* W_ResDesc(void* o, D3D12_RESOURCE_DESC* d) {
    (void)o;
    memset(d, 0, sizeof *d);
    d->Width = 1920;
    d->Height = 1080;
    d->Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    return d;
}
static D3D12_COMMAND_QUEUE_DESC* W_QueueDesc(Obj* o, D3D12_COMMAND_QUEUE_DESC* d) {
    memset(d, 0, sizeof *d);
    d->Type = (D3D12_COMMAND_LIST_TYPE)o->type;
    return d;
}
static HRESULT W_QueueQi(Obj* o, const IID* iid, void** pp) {
    *pp = 0;
    if (iid->Data1 != 0x0EC870A6u) return E_NOINTERFACE;  // IID_ID3D12CommandQueue
    *pp = o;
    return S_OK;
}
static HRESULT W_ChainQi(Obj* o, const IID* iid, void** pp) {
    *pp = 0;
    if (iid->Data1 != 0x94D99BDBu) return E_NOINTERFACE;  // IDXGISwapChain3; no waitable chain, no Streamline base
    *pp = o;
    return S_OK;
}
static HRESULT W_ChainQueue(Obj* o, const void* iid, void** pp) {
    (void)iid;
    *pp = o->queue;
    return o->queue ? S_OK : E_NOINTERFACE;
}
static HRESULT W_Buffer(void* o, UINT i, const void* iid, void** pp) { (void)o; (void)i; (void)iid; return W_Give(&O_res, pp); }
static HRESULT W_ChainNew(void* o, void* q, HWND h, const void* d, const void* f, void* out, void** pp) {
    (void)o; (void)q; (void)h; (void)d; (void)f; (void)out;
    return W_Give(&O_dummySc, pp);
}

// what D3D12 and DXGI are asked to do
typedef void (*EclFnW)(Obj* q, UINT n, Obj* const* lists);
typedef HRESULT (*PresentFnW)(Obj* sc, UINT sync, UINT flags);
typedef HRESULT (*Present1FnW)(Obj* sc, UINT sync, UINT flags, const void* p);
typedef HRESULT (*WaitFnW)(Obj* q, void* f, UINT64 v);
static void CatLists(char* b, size_t n, UINT c, Obj* const* l) {
    size_t k = 0;
    b[0] = 0;
    for (UINT i = 0; i < c && k < n; ++i) k += (size_t)snprintf(b + k, n - k, "%s%s", i ? " " : "", l[i]->name);
}
static void W_Ecl(Obj* q, UINT n, Obj* const* l) { char b[900]; CatLists(b, sizeof b, n, l); Say("D3D12 submit %s [%s]", q->name, b); }
static HRESULT W_Signal(Obj* q, void* f, UINT64 v) { (void)f; (void)v; Say("D3D12 signal %s", q->name); return S_OK; }
static HRESULT W_Wait(Obj* q, void* f, UINT64 v) { (void)f; (void)v; Say("D3D12 wait %s", q->name); return S_OK; }
static HRESULT W_Present(Obj* sc, UINT sync, UINT flags) {
    if (g_loopPresent > 0) {
        --g_loopPresent;
        return ((PresentFnW)sc->vt[8])(sc, sync, flags);
    }
    if (g_refuse && (flags & 0x200)) {
        g_refuse = 0;
        Say("DXGI present %s sync %u flags %X -> refused", sc->name, sync, flags);
        return (HRESULT)0x887A0001;
    }
    Say("DXGI present %s sync %u flags %X -> %08X", sc->name, sync, flags, (unsigned)g_presentHr);
    return g_presentHr;
}
static HRESULT W_Present1(Obj* sc, UINT sync, UINT flags, const void* p) { (void)p; return W_Present(sc, sync, flags); }
static HRESULT W_ProxyPresent(Obj* sc, UINT sync, UINT flags) {  // FidelityFX: the game's queue waits, then the frame is handed over
    Say("proxy present %s", sc->name);
    ((WaitFnW)O_gq.vt[15])(&O_gq, &O_fence, 1);
    ((WaitFnW)O_gq.vt[14])(&O_gq, &O_fence, 2);
    if (g_proxyNested) return ((PresentFnW)O_scB.vt[8])(&O_scB, sync, flags);
    return S_OK;
}
#define SLOT(vt, i, f) ((vt)[i] = (void*)(f))
static void WorldInit(void) {
    void** all[] = {g_vtQueue, g_vtDevice, g_vtChain, g_vtProxy, g_vtFactory, g_vtOther, g_vtRes, g_vtFence, g_vtHeap, g_vtBlob};
    const int len[] = {24, 64, 48, 48, 32, 96, 20, 16, 16, 8};
    for (int t = 0; t < 10; ++t)
        for (int i = 0; i < len[t]; ++i) SLOT(all[t], i, i == 1 || i == 2 ? W_One : W_Nop);
    SLOT(g_vtQueue, 0, W_QueueQi);
    SLOT(g_vtQueue, 7, W_DevOf); SLOT(g_vtQueue, 10, W_Ecl); SLOT(g_vtQueue, 14, W_Signal); SLOT(g_vtQueue, 15, W_Wait);
    SLOT(g_vtQueue, 18, W_QueueDesc);
    SLOT(g_vtDevice, 8, W_QueueNew); SLOT(g_vtDevice, 9, W_Q4); SLOT(g_vtDevice, 10, W_Q4); SLOT(g_vtDevice, 12, W_ListNew);
    SLOT(g_vtDevice, 14, W_HeapNew); SLOT(g_vtDevice, 15, W_Inc); SLOT(g_vtDevice, 16, W_RsNew); SLOT(g_vtDevice, 27, W_ResNew);
    SLOT(g_vtDevice, 36, W_FenceNew);
    for (int k = 0; k < 2; ++k) {
        void** v = k ? g_vtProxy : g_vtChain;
        SLOT(v, 0, W_ChainQi); SLOT(v, 7, W_ChainQueue); SLOT(v, 9, W_Buffer);
        SLOT(v, 8, k ? (void*)W_ProxyPresent : (void*)W_Present);
        SLOT(v, 22, W_Present1);
    }
    SLOT(g_vtFactory, 15, W_ChainNew);
    SLOT(g_vtRes, 7, W_DevOf); SLOT(g_vtRes, 8, W_Map); SLOT(g_vtRes, 10, W_ResDesc); SLOT(g_vtRes, 11, W_Va);
    SLOT(g_vtFence, 8, W_Done);
    SLOT(g_vtHeap, 9, W_Handle); SLOT(g_vtHeap, 10, W_Handle);
    for (int i = 0; i < 80; ++i) {
        if (i < 26) snprintf(g_listName[i], 8, "%c", 'a' + i);
        else snprintf(g_listName[i], 8, "#%d", i);
        g_lists[i].vt = g_vtOther;
        g_lists[i].name = g_listName[i];
        g_lists[i].device = &O_dev;
    }
}

// ---- Windows, as far as the install asks it ----
static int g_known = 1, g_modulesAt;  // d3d12.dll + dxgi.dll are there from g_modulesAt ms on
static int g_loadFails;
static int64_t SleptMs(void) { return (g_now - g_sleptFrom) / 10000; }
static HRESULT FkDevice(void* a, int l, const void* iid, void** pp) { (void)a; (void)l; (void)iid; return W_Give(&O_dev, pp); }
static HRESULT FkFactory(const void* iid, void** pp) { (void)iid; return W_Give(&O_factory, pp); }
static HRESULT FkSerialize(const void* d, int v, void** pp, void** err) { (void)d; (void)v; (void)err; return W_Give(&O_blob, pp); }
static HMODULE FkModule(const wchar_t* n) {
    if (n && (!_wcsicmp(n, L"d3d12.dll") || !_wcsicmp(n, L"dxgi.dll"))) return SleptMs() >= g_modulesAt ? (HMODULE)&g_known : 0;
    return GetModuleHandleW(n);
}
static HMODULE FkLoad(const wchar_t* n) { (void)n; return g_loadFails ? 0 : (HMODULE)&g_known; }
static FARPROC FkProc(HMODULE m, const char* n) {
    if (m != (HMODULE)&g_known) return GetProcAddress(m, n);
    return !strcmp(n, "D3D12CreateDevice") ? (FARPROC)(void*)FkDevice : !strcmp(n, "CreateDXGIFactory1") ? (FARPROC)(void*)FkFactory
           : (FARPROC)(void*)FkSerialize;
}

// ---- who calls: the game's code is what lies in section .game ----
#pragma code_seg(push, ".game")
static volatile int g_ret;
__declspec(noinline) static void GameEcl(Obj* q, UINT n, Obj* const* l) { ((EclFnW)q->vt[10])(q, n, l); ++g_ret; }
#pragma code_seg(pop)
__declspec(noinline) static void MwEcl(Obj* q, UINT n, Obj* const* l) { ((EclFnW)q->vt[10])(q, n, l); ++g_ret; }
static void GameRange(uintptr_t* lo, uintptr_t* hi) {
    const uint8_t* m = (const uint8_t*)GetModuleHandleA(0);
    const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)(m + ((const IMAGE_DOS_HEADER*)m)->e_lfanew);
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i)
        if (!memcmp(s[i].Name, ".game", 6)) {
            *lo = (uintptr_t)m + s[i].VirtualAddress;
            *hi = *lo + s[i].Misc.VirtualSize;
        }
}

// ---- Engine Fix's performance code, as the queue hook and the frame call it ----
static struct { int cbv, mirror, sbm, stamp, heads, warp; } g_ef;  // cbv: 1 in front of the game's lists, 2 on Engine Fix's copy queue
static Obj* EfList(Obj* const* l, UINT i) { return (Obj*)l[i]; }
static void EfTiles(Obj* q, UINT n, int game) { Say("ef tilestats %s n%u game%d", q->name, n, game); }
static void EfHead(Obj* q, UINT n, int game) { Say("diag submit %s n%u game%d", q->name, n, game); }
static void EfHeadDone(void) { Say("diag submit done"); }
static void EfScene(Obj* q) {
    Say("ef scenemirror %s", q->name);
    if (g_ef.sbm) ((WaitFnW)q->vt[15])(q, &O_fence, 3);
}
static int EfPrologue(Obj* q, UINT n, Obj* const* l, EclFnW orig, Obj* own) {
    Obj* arr[80];
    if (n >= 64) {
        orig(q, 1, &own);
        orig(q, n, l);
    } else {
        arr[0] = own;
        for (UINT i = 0; i < n; ++i) arr[i + 1] = EfList(l, i);
        orig(q, n + 1, arr);
    }
    ((WaitFnW)q->vt[14])(q, &O_fence, 4);
    return 1;
}
static int EfCbv(Obj* q, UINT n, Obj* const* l, EclFnW orig) {
    Say("ef cbvstage %s", q->name);
    if (q != &O_gq) return 0;
    if (g_ef.cbv == 1) return EfPrologue(q, n, l, orig, &O_cbv);
    if (g_ef.cbv == 2) {
        Obj* one[1] = {&O_cbv};
        ((EclFnW)O_efq.vt[10])(&O_efq, 1, one);
        ((WaitFnW)q->vt[15])(q, &O_fence, 5);
    }
    return 0;
}
static int EfMirror(Obj* q, UINT n, Obj* const* l, EclFnW orig) {
    Say("ef upmirror %s", q->name);
    return g_ef.mirror && q == &O_gq ? EfPrologue(q, n, l, orig, &O_um) : 0;
}
static UINT EfStampBefore(Obj* q, UINT n, Obj* const* l, Obj** arr) {  // 0 = not stamped
    if (!g_ef.stamp || q->type != 0 || n > 60) return 0;
    Say("ef fgstamp before %s", q->name);
    arr[0] = &O_t0;
    for (UINT i = 0; i < n; ++i) arr[i + 1] = EfList(l, i);
    arr[n + 1] = &O_t1;
    return n + 2;
}
static void EfStampAfter(Obj* q) {
    Say("ef fgstamp after");
    ((WaitFnW)q->vt[14])(q, &O_fence, 6);
}
static void EfWarpProxy(Obj* q) { Say("ef framewarp proxy, queue %s", q ? q->name : "-"); }
static void EfWarpBottom(void) { Say("ef framewarp bottom"); }
static void EfWarpApply(Obj* q, Obj* sc) { Say("ef framewarp apply %s on %s", sc->name, q->name); }
static void EfRates(double r, double t) { Say("ef rates %.1f ticks %.1f", r, t); }
static void ModEvent(int ev, long long a, long long b) {
    if (ev == 4) Say("diag event 4 %lldx%lld", a, b);
    else Say("diag event %d", ev);
}
static int g_rewrite;
static int ModFilter(uint32_t* sync, uint32_t* flags, int role) {
    Say("filter sync %u flags %X role %d", *sync, *flags, role);
    if (!g_rewrite) return 0;
    *sync = 0;
    *flags |= 0x200;
    return 1;
}

// ---- threads: one step at a time, each on the thread it belongs to ----
enum { T_GAME, T_WORK, T_FSR, T_PACER, T_COUNT };
typedef struct Step { void (*fn)(struct Step*); Obj* o; UINT n, sync, flags; Obj** lists; int k; HRESULT hr; } Step;
static struct { HANDLE go, done; Step* step; } g_thr[T_COUNT];
static DWORD WINAPI WorkerMain(LPVOID x) {
    static const char* const kNames[T_COUNT] = {"game", "work", "fsr", "pacer"};
    const int i = (int)(intptr_t)x;
    t_name = kNames[i];
    if (i == T_FSR) {
        typedef HRESULT(WINAPI * SetDescFn)(HANDLE, PCWSTR);
        SetDescFn set = (SetDescFn)(void*)GetProcAddress(GetModuleHandleW(L"kernelbase.dll"), "SetThreadDescription");
        if (set) set(GetCurrentThread(), L"AMD FSR Presenter Thread");
    }
    for (;;) {
        WaitForSingleObject(g_thr[i].go, INFINITE);
        g_thr[i].step->fn(g_thr[i].step);
        SetEvent(g_thr[i].done);
    }
}
static void ThreadsStart(void) {
    for (int i = 0; i < T_COUNT; ++i) {
        g_thr[i].go = CreateEventW(0, FALSE, FALSE, 0);
        g_thr[i].done = CreateEventW(0, FALSE, FALSE, 0);
        CloseHandle(CreateThread(0, 1 << 22, WorkerMain, (LPVOID)(intptr_t)i, 0, 0));
    }
}
static HRESULT On(int thread, Step s) {
    g_thr[thread].step = &s;
    SetEvent(g_thr[thread].go);
    WaitForSingleObject(g_thr[thread].done, INFINITE);
    return s.hr;
}

// what each harness provides (present_drive.h on the real tool)
typedef struct {
    void (*install)(int known);     // the tool's install thread, run to its end on this thread
    void (*ticks)(uint32_t n);      // the engine's frame counter
    void (*game_chain)(Obj* sc);    // the swapchain the engine presents (how the tool finds the proxy)
    void (*be_foreign)(void);       // this thread has no game code on its stack (a test thread always has)
} Harness;
static Harness g_h;
static uint32_t g_ticks;
static int g_ticksAt = -1;  // install: ms after its start
static uint32_t g_ticks0;
static void SleptTicks(void) {  // the engine runs at 60 Hz from g_ticksAt on
    const int64_t ms = SleptMs();
    g_ticks = g_ticks0 + (g_ticksAt >= 0 && ms >= g_ticksAt ? (uint32_t)((ms - g_ticksAt) * 60 / 1000) : 0);
    g_h.ticks(g_ticks);
}
#endif
