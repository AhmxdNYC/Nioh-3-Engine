// ---- hook installation ---------------------------------------------------------------------------------------------
bool PatchSlot(void** slot, void* hook, void** orig, const char* name) {
    dxgidiag::Note(dxgidiag::Hook, dxgidiag::Setup, slot, *slot);
    if (*slot == hook) return true;
    DWORD old;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) {
        OLOG("VirtualProtect(vtable %s) failed (%lu)", name, GetLastError());
        return false;
    }
    *orig = *slot;  // published before the slot so the hook never sees a null original
    MemoryBarrier();
    InterlockedExchangePointer(slot, hook);
    DWORD t;
    VirtualProtect(slot, sizeof(void*), old, &t);
    OLOG("hooked %s: vtable slot %p, original %s", name, (void*)slot, ModuleOf(*orig).c_str());
    return true;
}

LRESULT CALLBACK DummyWndProc(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcW(h, m, w, l); }

bool InstallHooks() {
    dxgidiag::Note(dxgidiag::Install, dxgidiag::Enter);
    wchar_t sys[MAX_PATH] = {};
    UINT n = GetSystemDirectoryW(sys, MAX_PATH);
    if (!n || n > MAX_PATH - 16) { OLOG("GetSystemDirectory failed"); return false; }
    const std::wstring d3d12Path = std::wstring(sys) + L"\\d3d12.dll", dxgiPath = std::wstring(sys) + L"\\dxgi.dll";
    // full paths: the bottom-most (system) DXGI, even if a wrapper dxgi.dll (OptiScaler, ReShade...) sits next to the exe
    HMODULE d3d12 = LoadLibraryW(d3d12Path.c_str());
    HMODULE dxgi = LoadLibraryW(dxgiPath.c_str());
    if (!d3d12 || !dxgi) { OLOG("loading system d3d12.dll/dxgi.dll failed (%lu)", GetLastError()); return false; }
    OLOG("system d3d12 %s, dxgi %s", ModuleOf(d3d12).c_str(), ModuleOf(dxgi).c_str());
    auto createDevice = reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(GetProcAddress(d3d12, "D3D12CreateDevice"));
    using CreateFactoryFn = HRESULT(WINAPI*)(REFIID, void**);
    auto createFactory = reinterpret_cast<CreateFactoryFn>(GetProcAddress(dxgi, "CreateDXGIFactory1"));
    if (!createDevice || !createFactory) { OLOG("D3D12CreateDevice/CreateDXGIFactory1 not exported"); return false; }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DummyWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"Nioh3EngineFixOsdDummy";
    RegisterClassExW(&wc);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd) { OLOG("dummy window creation failed (%lu)", GetLastError()); return false; }

    bool ok = false;
    IDXGIFactory2* factory = nullptr;
    ID3D12Device* dev = nullptr;
    ID3D12CommandQueue* q = nullptr;
    IDXGISwapChain1* sc = nullptr;
    do {
        dxgidiag::Note(dxgidiag::Factory, dxgidiag::Enter);
        HRESULT hr = createFactory(IID_PPV_ARGS(&factory));
        dxgidiag::Note(dxgidiag::Factory, dxgidiag::Returned, nullptr, nullptr, hr, true);
        if (FAILED(hr)) { OLOG("CreateDXGIFactory1 failed (hr %08lX)", (unsigned long)hr); break; }
        // D3D12 devices are per-adapter singletons: this returns the game's device (or vkd3d-proton's cached one)
        dxgidiag::Note(dxgidiag::Device, dxgidiag::Enter);
        hr = createDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev));
        dxgidiag::Note(dxgidiag::Device, dxgidiag::Returned, nullptr, nullptr, hr, true);
        if (FAILED(hr)) { OLOG("D3D12CreateDevice failed (hr %08lX)", (unsigned long)hr); break; }
        D3D12_COMMAND_QUEUE_DESC qd{};
        qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        dxgidiag::Note(dxgidiag::CommandQueue, dxgidiag::Enter);
        hr = dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&q));
        dxgidiag::Note(dxgidiag::CommandQueue, dxgidiag::Returned, nullptr, nullptr, hr, true);
        if (FAILED(hr)) { OLOG("CreateCommandQueue failed (hr %08lX)", (unsigned long)hr); break; }
        DXGI_SWAP_CHAIN_DESC1 sd{};
        sd.Width = 64;
        sd.Height = 64;
        sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.SampleDesc.Count = 1;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount = 2;
        sd.Scaling = DXGI_SCALING_STRETCH;
        sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        dxgidiag::Note(dxgidiag::SwapChain, dxgidiag::Enter);
        hr = factory->CreateSwapChainForHwnd(q, hwnd, &sd, nullptr, nullptr, &sc);
        dxgidiag::Note(dxgidiag::SwapChain, dxgidiag::Returned, nullptr, nullptr, hr, true);
        if (FAILED(hr)) { OLOG("dummy CreateSwapChainForHwnd failed (hr %08lX)", (unsigned long)hr); break; }
        void** vt = *reinterpret_cast<void***>(sc);
        void** qvt = *reinterpret_cast<void***>(q);
        OLOG("dummy swapchain %p, vtable %s; dummy queue vtable %s", (void*)sc, ModuleOf(vt).c_str(), ModuleOf(qvt).c_str());
        // In diagnostics mode validate the interface before reading its extended vtable.
        // The off path retains the original installation behavior.
        void** csVt = vt;
        if (dxgidiag::Enabled()) {
            IDXGISwapChain3* sc3 = nullptr;
            const HRESULT qi = sc->QueryInterface(IID_PPV_ARGS(&sc3));
            dxgidiag::Note(dxgidiag::ColorSpace, dxgidiag::Setup, sc, nullptr, qi, true);
            csVt = SUCCEEDED(qi) && sc3 ? *reinterpret_cast<void***>(sc3) : nullptr;
            if (sc3) sc3->Release();
        }
        // release the dummy objects before patching, so none of their calls go through our hooks
        sc->Release();
        sc = nullptr;
        // queue first: by the time Present is hooked the game's queue is being captured (fallback for proxy swapchains)
        if (!PatchSlot(&qvt[kSlotExecuteCommandLists], (void*)&HkExecuteCommandLists, (void**)&g_origEcl, "ExecuteCommandLists"))
            g_origEcl = nullptr;
        else {
            g_eclSlot = &qvt[kSlotExecuteCommandLists];
            EclDiagStart("after the hook install");
        }
        // #172772: names the FG proxy's game queue (first Wait inside the proxy's Present)
        if (!PatchSlot(&qvt[kSlotQueueWait], (void*)&HkQueueWait, (void**)&g_origQueueWait, "CommandQueue::Wait"))
            g_origQueueWait = nullptr;
        if (tilestats::WantsHooks()) tilestats::InstallOnQueueVtable(qvt, /*eclViaOsd=*/g_origEcl != nullptr);
        g_realPresent = reinterpret_cast<PresentFn>(vtdisk::OriginalSlotValue(&vt[kSlotPresent]));
        g_realPresent1 = reinterpret_cast<Present1Fn>(vtdisk::OriginalSlotValue(&vt[kSlotPresent1]));
        OLOG("DXGI Present from disk: %s (slot %s), Present1: %s (slot %s)",
             g_realPresent ? ((void*)g_realPresent == vt[kSlotPresent] ? "same" : "differs") : "unknown", ModuleOf(vt[kSlotPresent]).c_str(),
             g_realPresent1 ? ((void*)g_realPresent1 == vt[kSlotPresent1] ? "same" : "differs") : "unknown", ModuleOf(vt[kSlotPresent1]).c_str());
        bool a = PatchSlot(&vt[kSlotPresent], (void*)&HkPresent, (void**)&g_origPresent, "Present");
        bool b = PatchSlot(&vt[kSlotPresent1], (void*)&HkPresent1, (void**)&g_origPresent1, "Present1");
        if (csVt) g_realSetCs1 = reinterpret_cast<SetCs1Fn>(vtdisk::OriginalSlotValue(&csVt[kSlotSetColorSpace1]));
        if (csVt && !PatchSlot(&csVt[kSlotSetColorSpace1], (void*)&HkSetColorSpace1, (void**)&g_origSetCs1, "SetColorSpace1"))
            OLOG("SetColorSpace1 not hooked - HDR10 text brightness is not adjusted");
        ok = a || b;
    } while (false);
    SafeRelease(sc);
    SafeRelease(q);
    SafeRelease(dev);
    SafeRelease(factory);
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    dxgidiag::Note(dxgidiag::Install, dxgidiag::Returned, nullptr, nullptr, ok ? S_OK : E_FAIL, true);
    return ok;
}

bool InstallGpuOptSafe() {
    __try {
        return gpuopt::InstallNow();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        OLOG("gpuopt: exception %08lX in InstallNow - gpuopt off for this session", GetExceptionCode());
        return false;
    }
}

DWORD WINAPI InstallThread(LPVOID) {
    const DWORD t0 = GetTickCount();
    if (g_info.known) {
        // wait until the engine renders: G exists and its frame counter advances (device + swapchain exist by then)
        uint32_t first = 0;
        bool haveFirst = false, running = false;
        while (GetTickCount() - t0 < 300000) {
            uint8_t* G = EngineG();
            uint32_t fc = 0;
            if (G && Rd(G + kOffFrameCounter, fc)) {
                if (!haveFirst) first = fc, haveFirst = true;
                else if (fc - first >= 30) { running = true; break; }
            }
            Sleep(100);
        }
        if (running) OLOG("engine is rendering (%lu ms after start) - installing the Present hook", GetTickCount() - t0);
        else OLOG("engine frame counter did not advance within %lu ms - installing the Present hook anyway", GetTickCount() - t0);
    } else {
        while (GetTickCount() - t0 < 120000 && !(GetModuleHandleW(L"d3d12.dll") && GetModuleHandleW(L"dxgi.dll"))) Sleep(250);
        Sleep(10000);
        OLOG("engine readouts off on this game build: installing the Present hook %lu ms after start", GetTickCount() - t0);
        PSkip_UnknownBuild("EngineFix", "overlay engine readouts (frame / CPU-thread numbers)", nullptr);  // #169438
    }
    if (!InstallHooks()) {
        OLOG("Present hook NOT installed - no overlay this session (the patches are unaffected)");
        menu::Disable("the overlay's Present hook could not be installed");
    } else if (menu::Enabled()) {
        menu::InstallInputHooks();
    }
    // GPU barrier batching (gpuopt.cpp): install its command-list hooks now that the engine renders (it installs by
    // itself later otherwise). A failure only disables gpuopt; the overlay and the patches go on.
    if (gpuopt::GetState() != gpuopt::State::Off && !InstallGpuOptSafe())
        OLOG("gpuopt: hooks not installed (see the GPUOPT: lines) - the overlay and the patches are unaffected");
    // PSO bytecode swap / dump: late path, only does something when the IAT hook missed the engine's device
    if (psoswap::GetState() != psoswap::State::Off) psoswap::InstallNow();
    return 0;
}

float IniFloat(const wchar_t* ini, const wchar_t* sec, const wchar_t* key, float def) {
    wchar_t b[64] = {};
    GetPrivateProfileStringW(sec, key, L"", b, 64, ini);
    if (!b[0]) return def;
    wchar_t* e = nullptr;
    double v = wcstod(b, &e);
    return e == b ? def : (float)v;
}
