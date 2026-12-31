// present_install.h - puts the hooks in (part of present.c). A throw-away device, queue and swapchain on a hidden window, made with the
// SYSTEM d3d12.dll and dxgi.dll (under Proton DXVK's and vkd3d-proton's), give the vtables that every such object shares; they are
// released before the slots are changed. So the hooks see the bottom-most Present, below any wrapper DLL next to the game, and other
// overlays' inline hooks stay in the chain.
#pragma once

static int32_t PatchSlot(void** slot, void* hook, void** orig, const char* name) {
    N3Page page;
    PrTraceNote(N3PR_M_HOOK, N3PR_S_SETUP, slot, *slot, 0, 0, 0);
    if (*slot == hook) return 1;
    if (!N3PageOpen(&page, slot, sizeof *slot, PAGE_READWRITE)) {  // one patcher at a time in the process (shared/freeze_guard.h)
        SLOG("PRESENT: %s not hooked: its table could not be unlocked (%lu)", name, GetLastError());
        return 0;
    }
    *orig = *slot;  // before the slot: the hook never meets a missing original
    MemoryBarrier();
    InterlockedExchangePointer((PVOID volatile*)slot, hook);
    N3PageClose(&page);
    SLOG("PRESENT: hooked %s (slot %p, original %s)", name, (void*)slot, WHERE(*orig));
    return 1;
}
static const char* SameText(const void* real, const void* slot) { return !real ? "unknown" : real == slot ? "same" : "differs"; }

typedef struct { IDXGIFactory2* factory; ID3D12Device* dev; ID3D12CommandQueue* q; IDXGISwapChain1* sc; } PrDummy;
static int32_t DummyStep(uint32_t method, const char* what, HRESULT hr) {
    PrTraceNote(method, N3PR_S_RETURNED, NULL, NULL, hr, 1, 0);
    if (FAILED(hr)) SLOG("PRESENT: %s failed (%08lX)", what, (unsigned long)hr);
    return SUCCEEDED(hr);
}
#define DUMMY(method, what, call) (PrTraceNote(method, N3PR_S_ENTER, NULL, NULL, 0, 0, 0), DummyStep(method, what, call))
static int32_t DummyMake(PrDummy* d, HWND w) {
    typedef HRESULT(WINAPI * FactoryFn)(REFIID, void**);
    wchar_t p[MAX_PATH + 16];
    const UINT n = GetSystemDirectoryW(p, MAX_PATH);
    D3D12_COMMAND_QUEUE_DESC qd = {0};
    DXGI_SWAP_CHAIN_DESC1 sd = {0};
    PFN_D3D12_CREATE_DEVICE device;
    FactoryFn factory;
    HMODULE d3d12, dxgi;
    if (!n || n >= MAX_PATH) return 0;
    wcscpy_s(p + n, 16, L"\\d3d12.dll");
    d3d12 = LoadLibraryW(p);
    wcscpy_s(p + n, 16, L"\\dxgi.dll");
    dxgi = LoadLibraryW(p);
    if (!d3d12 || !dxgi) {
        SLOG("PRESENT: the system's d3d12.dll / dxgi.dll did not load (%lu)", GetLastError());
        return 0;
    }
    device = (PFN_D3D12_CREATE_DEVICE)(void*)GetProcAddress(d3d12, "D3D12CreateDevice");
    factory = (FactoryFn)(void*)GetProcAddress(dxgi, "CreateDXGIFactory1");
    if (!device || !factory) {
        SLOG("PRESENT: D3D12CreateDevice / CreateDXGIFactory1 not exported");
        return 0;
    }
    qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    sd.Width = sd.Height = 64;
    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 2;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    return DUMMY(N3PR_M_FACTORY, "CreateDXGIFactory1", factory(&IID_IDXGIFactory2, (void**)&d->factory)) &&
           DUMMY(N3PR_M_DEVICE, "D3D12CreateDevice", device(NULL, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, (void**)&d->dev)) &&
           DUMMY(N3PR_M_QUEUE, "CreateCommandQueue", d->dev->lpVtbl->CreateCommandQueue(d->dev, &qd, &IID_ID3D12CommandQueue, (void**)&d->q)) &&
           DUMMY(N3PR_M_SWAPCHAIN, "CreateSwapChainForHwnd",
                 d->factory->lpVtbl->CreateSwapChainForHwnd(d->factory, (IUnknown*)d->q, w, &sd, NULL, NULL, &d->sc));
}
static void DummyFree(PrDummy* d) {
    if (d->sc) d->sc->lpVtbl->Release(d->sc);
    if (d->q) d->q->lpVtbl->Release(d->q);
    if (d->dev) d->dev->lpVtbl->Release(d->dev);
    if (d->factory) d->factory->lpVtbl->Release(d->factory);
}
static int32_t InstallHooks(void) {
    WNDCLASSEXW wc = {0};
    PrDummy d = {0};
    void **vt = NULL, **qvt = NULL, **cs = NULL;
    int32_t a = 0, b = 0;
    HWND w;
    PrTraceNote(N3PR_M_INSTALL, N3PR_S_ENTER, NULL, NULL, 0, 0, 0);
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"Nioh3PresentDummy";
    RegisterClassExW(&wc);
    w = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, NULL, NULL, wc.hInstance, NULL);
    if (!w) SLOG("PRESENT: no hidden window (%lu)", GetLastError());
    else if (DummyMake(&d, w)) {
        IDXGISwapChain3* sc3 = NULL;
        const HRESULT hr = d.sc->lpVtbl->QueryInterface(d.sc, &IID_IDXGISwapChain3, (void**)&sc3);
        PrTraceNote(N3PR_M_COLORSPACE, N3PR_S_SETUP, d.sc, NULL, hr, 1, 0);
        vt = *(void***)d.sc;
        qvt = *(void***)d.q;
        if (SUCCEEDED(hr) && sc3) {
            cs = *(void***)sc3;
            sc3->lpVtbl->Release(sc3);
        }
        SLOG("PRESENT: swapchains are %s, queues %s", WHERE(vt), WHERE(qvt));
    }
    DummyFree(&d);  // before the slots change: none of its calls go through the hooks
    if (vt) {
        // the queue first: its captures are there when the first Present comes
        if (PatchSlot(&qvt[SLOT_ECL], (void*)HkEcl, (void**)&g_origEcl, "ExecuteCommandLists")) {
            g_eclSlot = &qvt[SLOT_ECL];
            CensusStart("after the install");
        }
        PatchSlot(&qvt[SLOT_QUEUE_WAIT], (void*)HkQueueWait, (void**)&g_origWait, "CommandQueue::Wait");
        g_realPresent = (PrPresentFn)DiskSlot(&vt[SLOT_PRESENT]);
        g_realPresent1 = (PrPresent1Fn)DiskSlot(&vt[SLOT_PRESENT1]);
        SLOG("PRESENT: DXGI's functions on disk: Present %s, Present1 %s", SameText((void*)g_realPresent, vt[SLOT_PRESENT]),
             SameText((void*)g_realPresent1, vt[SLOT_PRESENT1]));
        a = PatchSlot(&vt[SLOT_PRESENT], (void*)HkPresent, (void**)&g_origPresent, "Present");
        b = PatchSlot(&vt[SLOT_PRESENT1], (void*)HkPresent1, (void**)&g_origPresent1, "Present1");
        if (cs) {
            g_realColor = (PrColorFn)DiskSlot(&cs[SLOT_COLORSPACE]);
            PatchSlot(&cs[SLOT_COLORSPACE], (void*)HkColorSpace, (void**)&g_origColor, "SetColorSpace1");
        } else SLOG("PRESENT: no IDXGISwapChain3: HDR is not noticed");
    }
    if (w) DestroyWindow(w);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    PrTraceNote(N3PR_M_INSTALL, N3PR_S_RETURNED, NULL, NULL, a || b ? S_OK : E_FAIL, 1, 0);
    return a || b;
}

#define SITE_STAGES (N3PR_ST_INSTALLED | N3PR_ST_CONTEXT | N3PR_ST_CONTEXT_LOST | N3PR_ST_FRAME | N3PR_ST_RATES | N3PR_ST_TICK | \
                     N3PR_ST_BEFORE_DRAW | N3PR_ST_DRAW | N3PR_ST_PRESENTED)
// When: PrInstallStep. The game's code is searched on the way, so the counter is known as soon as the code is unpacked.
static DWORD WINAPI InstallThread(LPVOID x) {
    const DWORD t0 = GetTickCount();
    PrInstall st = {0};
    int32_t what, ok;
    (void)x;
    for (;;) {
        const int32_t known = GameFind(GetTickCount() - t0);
        uint32_t ticks = 0, wait = 0;
        const int32_t have = GameTicks(&ticks);
        what = PrInstallStep(&st, known, GetTickCount() - t0, have, ticks, GetModuleHandleW(L"d3d12.dll") && GetModuleHandleW(L"dxgi.dll"), &wait);
        if (what != PR_INST_WAIT) break;
        Sleep(wait < 250 ? wait : 250);
    }
    SLOG("PRESENT: %s, %lu ms after the start", what == PR_INST_ANYWAY ? "the engine's frame counter never moved" :
         g_gamePtr ? "the engine renders" : "the engine's frame counter is not found yet", GetTickCount() - t0);
    if (!PrHookWanted()) SLOG("PRESENT: no module asks for the game's frames or submissions: nothing is hooked until one does");
    while (!PrHookWanted()) Sleep(1000);
    ok = InstallHooks();
    if (!ok) Log(N3_LOG_ERROR, "PRESENT: Present is NOT hooked: no menu, no overlay and no frame events this session%s%s", "", "");
    PrSiteDelivers(SITE_STAGES | (g_origEcl ? N3PR_ST_SUBMIT : 0));
    PrInstalled(ok);
    return 0;
}
static DWORD WINAPI ToolThread(LPVOID x) {
    const DWORD t0 = GetTickCount();
    InstallThread(x);
    if (g_origPresent || g_origPresent1) {
        // When Intel XeSS-FG (libxess_fg.dll) or another FG proxy + OptiScaler bypasses Streamline's wrapper vtable,
        // HkPresent is never called — probe GameChain() directly so HkProxyPresent hooks the game's active swapchain.
        for (int32_t i = 0; i < 60 && !g_proxyVt && !g_cur; ++i) {
            ProbeProxy();
            if (g_proxyVt || g_cur) break;
            Sleep(250);
        }
    }
    GameFindLate(t0);
    if ((g_origPresent || g_origPresent1) && !g_proxyVt) ProbeProxy();
    GameReport();
    return 0;
}
static void InstallStart(void) {
    HANDLE t;
    PrSiteAttach("Present");
    PrSiteDelivers(SITE_STAGES | N3PR_ST_SUBMIT);
    t = CreateThread(NULL, 0, ToolThread, NULL, 0, NULL);
    if (t) {
        CloseHandle(t);
        return;
    }
    Log(N3_LOG_ERROR, "PRESENT: no install thread: nothing is hooked%s%s", "", "");
    PrInstalled(0);
}
