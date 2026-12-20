// ---- statistics (all touched under g_lock from the present hook) ---------------------------------------------------
// Presents per swapchain, counted for EVERY hooked outermost Present (any thread, before the overlay lock). With FSR
// frame generation behind Streamline's interposer two swapchain objects present through the same vtable: the game
// thread presents its rendered frames to the FG proxy chain (our drawing chain), the "AMD FSR Presenter Thread" presents
// rendered + generated frames to the inner chain. Displayed fps = the busiest chain; rendered fps = the quietest active
// chain when two are active.
struct ScCount {
    IDXGISwapChain* volatile sc;
    volatile LONG64 n;
    volatile LONG64 last;
};
ScCount g_sc[4] = {};
void (*volatile g_rateSink)(double, double) = nullptr;  // TG governor (dllmain), set before Start
volatile DWORD g_fsrTid = 0;          // the FidelityFX presenter thread (by name), 0 = never seen
volatile LONG64 g_lastFsrPresent = 0;
volatile LONG g_fsrSeen = 0;
volatile LONG64 g_nGame = 0, g_nFsr = 0;  // presents per THREAD role (1.7.13): the game/render thread vs the FSR presenter thread
thread_local int t_isFsr = 0;        // this thread is the FidelityFX presenter (set by NotePresentThread)
thread_local int t_named = 0;        // this thread's presents were looked at (name logged / FSR presenter checked)
thread_local int t_foreign = 0;      // GH #133/#134: this thread presents but runs no game code (DLSS-G pacer etc.)

// GH #133/#134: walk this thread's stack once. A frame-generation pacer (DLSS-G "nv.sl.dlss_g.thread.pacer", whose name
// can still be empty on its first Present) never runs Nioh3.exe code; the game's own present always does.
presenter_role::Role PresentThreadRole() {
    auto range = [](HMODULE m) {
        presenter_role::Range r;
        if (!m) return r;
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(m);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const uint8_t*>(m) + dos->e_lfanew);
        r.lo = (uintptr_t)m;
        r.hi = r.lo + nt->OptionalHeader.SizeOfImage;
        return r;
    };
    const presenter_role::Range exe = range(GetModuleHandleW(nullptr));
    const presenter_role::Range start[2] = {range(GetModuleHandleW(L"ntdll.dll")), range(GetModuleHandleW(L"kernel32.dll"))};
    uintptr_t frames[248];
    int n = 0;
    while (n + 62 <= 248) {  // chunks of 62 (the documented per-call limit on old systems)
        const USHORT got = RtlCaptureStackBackTrace((DWORD)n, 62, reinterpret_cast<PVOID*>(frames + n), nullptr);
        n += got;
        if (got < 62) break;
    }
    if (n >= 248) return presenter_role::Unknown;  // deeper than we looked: the last frame is not the thread start
    return presenter_role::Classify(frames, n, exe, start, 2);
}
presenter_role::Role PresentThreadRoleSafe() {  // no C++ objects here: __try needs a function without unwinding
    __try {
        return PresentThreadRole();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return presenter_role::Unknown;
    }
}

void CountPresent(IDXGISwapChain* sc, int64_t now) {
    for (ScCount& e : g_sc)
        if (e.sc == sc) {
            InterlockedIncrement64(&e.n);
            e.last = now;
            return;
        }
    for (ScCount& e : g_sc) {  // a free slot, or one whose chain went quiet (> 2 s)
        IDXGISwapChain* cur = e.sc;
        if (cur && Secs(now - e.last) <= 2.0) continue;
        if (InterlockedCompareExchangePointer(reinterpret_cast<PVOID volatile*>(&e.sc), sc, cur) == cur) {
            e.n = 1;
            e.last = now;
            return;
        }
    }
}

volatile DWORD g_gamePresentTid = 0;  // 1.7.58: the thread that presents the game's real frames (thrsched RTP / TSTATE)

void NotePresentThread(int64_t now) {
    const DWORD tid = GetCurrentThreadId();
    if (tid == g_fsrTid) g_lastFsrPresent = now;
    if (t_named) {
        if (!t_isFsr) {
            g_gamePresentTid = tid;
            presite::NoteTid(tid);
        }
        InterlockedIncrement64(t_isFsr ? &g_nFsr : &g_nGame);
        return;
    }
    t_named = 1;
    std::string name = ThreadName();
    if (name.find("FSR") != std::string::npos || name.find("FrameInterpolation") != std::string::npos) {
        g_fsrTid = tid;
        g_lastFsrPresent = now;
        InterlockedExchange(&g_fsrSeen, 1);
        t_isFsr = 1;
    }
    const presenter_role::Role role = PresentThreadRoleSafe();
    t_foreign = !t_isFsr && role == presenter_role::Foreign;
    if (!t_isFsr) g_gamePresentTid = tid;
    if (!t_isFsr) presite::NoteTid(tid);  // 2.0.28: the Present tool hands it to FramePacing (RTP / TSTATE)
    InterlockedIncrement64(t_isFsr ? &g_nFsr : &g_nGame);
    OLOG("Present called from thread %lu \"%s\"%s", tid, name.c_str(),
         t_foreign ? " - no game code on its stack (frame-generation presenter): the overlay will not draw on the game queue from it"
                   : role == presenter_role::Game ? "" : " (stack role unknown)");
}

// #154769 FG proxy chain (Ally/Proton): with FSR frame generation the game's present thread (1A82298) calls Present on
// its own swapchain [GfxDevice+7730h] (1A822B8), which is then the FidelityFX FG proxy (statically linked in Nioh3.exe).
// Under Proton that proxy's Present never reaches our bottom hook: only the "AMD FSR Presenter Thread" does, with real +
// generated frames from one call site, so the game thread reads 0/s and the tick rate stood in for "rendered" (60 ticks
// at a 60 cap vs 31 real frames -> ratio 1.03 -> "paused"). We count the proxy's Present calls instead (counting thunk,
// arguments untouched). Probed only while the presenter runs and the game thread's presents do not reach the bottom
// hook, so the PC's thread mode (game thread counted below the proxy) is never changed.
constexpr uint32_t kRvaGfxDevice = 0x45BA588;  // g_GfxDevice (pmode.cpp)
constexpr uint32_t kOffGameSwapchain = 0x7730;  // [dev+7730h] = the swapchain the present thread presents (1A822B8)
volatile LONG64 g_nProxy = 0;
using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
PresentFn volatile g_origProxyPresent = nullptr;
void** volatile g_proxyVt = nullptr;  // the proxy vtable whose Present slot we patched
bool g_proxyModeLogged = false;
HRESULT STDMETHODCALLTYPE HkPresent(IDXGISwapChain* sc, UINT sync, UINT flags);
// #172664: with FSR frame generation running, the bottom swapchain is presented only by the "AMD FSR Presenter Thread",
// which has no DIRECT queue of its own; drawing there would submit on the game's queue from the FSR thread (the original
// crash), so OnPresent refused it - and the frame tick (menu input, PauseDetect, stats) sat behind that refusal, leaving
// menu_pause stuck at 1 and the mod menu dead in the field. The game thread still calls the FG proxy's Present once per
// REAL frame, after submitting that frame on its own DIRECT queue (ExecuteCommandLists on the same thread). That call is
// the overlay's present site while the proxy is hooked: same thread and queue as with frame generation off, and the proxy's
// back buffer (FidelityFX replacement buffer) is drawn before the proxy hands it to the presenter. The bottom present
// nested inside it (FG paused/off) or coming from the presenter thread then only counts.
thread_local int t_inProxy = 0;       // this thread is inside the FG proxy's Present
thread_local int t_inProxyCall = 0;   // OnPresent runs for the FG proxy's present (before the original is called)
thread_local int t_proxyTicked = 0;   // ... and that Present ran the overlay frame tick
volatile LONG64 g_proxyTickAt = 0;    // last QPC the proxy present ran the overlay frame tick
HRESULT STDMETHODCALLTYPE HkProxyPresent(IDXGISwapChain* sc, UINT sync, UINT flags);  // defined after Hooked
// #172772: the FG proxy's game queue. The proxy's Present makes the game queue wait for the presenter's composite
// (ID3D12CommandQueue::Wait, its first queue call) and signals it once the frame is handed over; the presenter copies the
// back buffer only after that signal. Pixels submitted on any other queue are not ordered with that copy: on Main PC the
// overlay's captured queue (last DIRECT queue of the present thread) was not the proxy's game queue, and the menu drawn
// into the proxy back buffer never reached the screen (0/10 shots). The first Wait made inside the proxy's Present
// names that queue; the overlay submits on it from the next frame on (same device checked).
using QueueWaitFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12CommandQueue*, ID3D12Fence*, UINT64);
constexpr int kSlotQueueWait = 15;
QueueWaitFn g_origQueueWait = nullptr;
SRWLOCK g_proxyQLock = SRWLOCK_INIT;
ID3D12CommandQueue* g_proxyQ = nullptr;  // AddRef'd: the queue the FG proxy's Present waits on / signals
thread_local int t_proxyWaitSeen = 0;
void NoteProxyQueue(ID3D12CommandQueue* q);
thread_local ID3D12CommandQueue* t_lastWaitQ = nullptr;  // #173519: last queue this thread made Wait (raw, compare only)
HRESULT STDMETHODCALLTYPE HkQueueWait(ID3D12CommandQueue* q, ID3D12Fence* f, UINT64 v) {
    t_lastWaitQ = q;
    t_lastWaitEpoch = QEpoch();
    if (t_inProxy && !t_proxyWaitSeen) {
        t_proxyWaitSeen = 1;
        NoteProxyQueue(q);
    }
    return g_origQueueWait(q, f, v);
}
// AddRef'd FG proxy game queue on the overlay's device, or nullptr
ID3D12CommandQueue* ProxyQueueFor(ID3D12Device* dev);
bool PatchSlot(void** slot, void* hook, void** orig, const char* name);

void ProbeProxy() {
    static void* lastSc = nullptr;
    static bool otherLogged = false;
    uintptr_t dev = 0;
    void* sc = nullptr;
    void** vt = nullptr;
    void* present = nullptr;
    if (!g_info.known || !g_info.base || !Rd(g_info.base + Grva(kRvaGfxDevice), dev) || dev < 0x10000) return;
    if (!Rd(reinterpret_cast<const uint8_t*>(dev) + kOffGameSwapchain, sc) || !sc || sc == lastSc) return;
    lastSc = sc;
    if (!Rd(sc, vt) || !vt || !Rd(vt + kSlotPresent, present) || !present) return;
    if (present == reinterpret_cast<void*>(&HkPresent) || present == reinterpret_cast<void*>(&HkProxyPresent)) return;
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(vt), &m)) return;  // vtable not in a module image: not a swapchain class
    if (g_proxyVt && g_proxyVt != vt) {
        if (!otherLogged) OLOG("FG proxy: game swapchain %p has another vtable (%s) - only the first proxy class is counted", sc, ModuleOf(vt).c_str());
        otherLogged = true;
        return;
    }
    // PatchSlot publishes the original before the hook, so HkProxyPresent never calls a null original
    if (PatchSlot(vt + kSlotPresent, reinterpret_cast<void*>(&HkProxyPresent),
                  reinterpret_cast<void**>(const_cast<PresentFn*>(&g_origProxyPresent)), "FG proxy Present (#154769)")) {
        g_proxyVt = vt;
        OLOG("FG proxy: game swapchain %p (vtable %s) - its presents count as the rendered frames", sc, ModuleOf(vt).c_str());
    }
}

struct Stats {
    int64_t winStart = 0;
    uint32_t frame0 = 0;
    IDXGISwapChain* snapSc[4] = {};
    LONG64 snapN[4] = {};
    LONG64 snapGame = 0, snapFsr = 0, snapProxy = 0;
    double dtSum = 0;
    int dtN = 0;
    bool haveRates = false, haveReal = false, fgActive = false;
    double realFps = 0, presentFps = 0, tickFps = 0, frameMs = 0, speed = 0, ratio = 0;
    int chains = 0;             // swapchains that presented in the last window
    double gameThreadFps = 0, presenterFps = 0;  // per-thread present rates of the last window
    double proxyFps = 0;                         // FG proxy chain presents/s (#154769)
    int64_t lastLog = 0;
    uint64_t draws = 0, skips = 0;
};
Stats g_st;

// not reset with the swapchain: FG-setting change log and the menu's "switching" window
int g_fgLogged = -2, g_upLogged = -2;
int64_t g_fgSwitchAt = 0;

void SnapCounts(Stats& s) {
    for (int i = 0; i < 4; ++i) {
        s.snapSc[i] = g_sc[i].sc;
        s.snapN[i] = g_sc[i].n;
    }
    s.snapGame = g_nGame;
    s.snapFsr = g_nFsr;
}

void UpdateStats(int64_t now) {
    uint8_t* G = EngineG();
    if (G) {
        int fps = 0;
        if (Rd(G + kOffFpsForDt, fps) && fps > 0 && fps < 100000) {
            g_st.dtSum += (double)vrr_scale / (double)fps;  // game seconds advanced per engine frame
            ++g_st.dtN;
        }
    }
    if (g_st.winStart == 0) {
        g_st.winStart = now;
        SnapCounts(g_st);
        if (G) Rd(G + kOffFrameCounter, g_st.frame0);
        g_st.lastLog = now;
        return;
    }
    const double el = Secs(now - g_st.winStart);
    if (el < 0.5) return;
    uint32_t fr = 0;
    g_st.haveReal = G && Rd(G + kOffFrameCounter, fr);
    g_st.tickFps = g_st.haveReal ? (double)(uint32_t)(fr - g_st.frame0) / el : 0.0;
    g_st.frame0 = fr;
    // per-swapchain present rates over the window (a slot reassigned mid-window is ignored for this window)
    double hi = 0, lo = 0;
    int chains = 0;
    for (int i = 0; i < 4; ++i) {
        IDXGISwapChain* sc = g_sc[i].sc;
        if (!sc || sc != g_st.snapSc[i]) continue;
        const double r = (double)(g_sc[i].n - g_st.snapN[i]) / el;
        if (r < 1.0) continue;
        if (!chains || r > hi) hi = r;
        if (!chains || r < lo) lo = r;
        ++chains;
    }
    // per THREAD (1.7.13): on the PC the FSR presenter presents into the SAME swapchain, so per-chain counting sees one chain.
    // The game/render thread's presents are the real frames, the presenter thread's the displayed ones (real + generated).
    const double gameR = (double)(g_nGame - g_st.snapGame) / el, fsrR = (double)(g_nFsr - g_st.snapFsr) / el;
    SnapCounts(g_st);
    g_st.chains = chains;
    g_st.gameThreadFps = gameR;
    g_st.presenterFps = fsrR;
    const bool presenterNow = g_lastFsrPresent && Secs(now - g_lastFsrPresent) < 1.0;
    if (presenterNow && gameR < 5.0) ProbeProxy();  // #154769: game thread presents to an FG proxy we do not see
    const double proxyR = (double)(g_nProxy - g_st.snapProxy) / el;
    g_st.snapProxy = g_nProxy;
    g_st.proxyFps = proxyR;
    // rendered / displayed / FG running: fgrates.h (thread mode, proxy mode #154769, fallback)
    fgrates::In fin;
    fin.gameR = gameR;
    fin.fsrR = fsrR;
    fin.proxyR = proxyR;
    fin.hi = hi;
    fin.lo = lo;
    fin.chains = chains;
    fin.tickFps = g_st.tickFps;
    fin.presenterRecent = presenterNow;
    fin.wasActive = g_st.fgActive;
    const fgrates::Out fo = fgrates::Pick(fin);
    g_st.realFps = fo.rendered;
    g_st.presentFps = fo.displayed;
    g_st.frameMs = fo.rendered > 0.5 ? 1000.0 / fo.rendered : 0.0;
    g_st.speed = g_st.dtN ? g_st.tickFps * g_st.dtSum / g_st.dtN : 0.0;  // game seconds per real second
    g_st.ratio = fo.ratio;
    g_st.fgActive = fo.active;
    if (fo.mode == fgrates::kProxy && !g_proxyModeLogged) {
        g_proxyModeLogged = true;
        OLOG("FG rates: real frames counted on the FG proxy swapchain (%.1f/s), displayed %.1f/s - the game thread presents "
             "%.1f/s to the bottom chain (#154769)", proxyR, hi, gameR);
    }
    g_st.haveRates = true;
    if (g_rateSink) g_rateSink(g_st.realFps, g_st.tickFps);  // TG governor (dllmain)
    if (g_info.known) {  // the game's FG / upscaler settings: logged at the first window and whenever they change
        const int fg = ReadCfg(kRvaFrameGen), up = ReadCfg(kRvaUpscaler);
        if (fg != g_fgLogged || up != g_upLogged) {
            const char* a = FgTypeName(fg);
            const char* b = FgTypeName(up);
            OLOG("game settings: FRAME_GENERATION %s (%d), RESOLUTION_SCALING %s (%d)%s", a ? a : "?", fg, b ? b : "?", up,
                 g_fgLogged == -2 ? "" : " - changed");
            g_fgLogged = fg;
            g_upLogged = up;
        }
    }
    {   // FG state transitions with the reason
        static int lastState = -1, lastReason = -1;
        const FgStatus fs = FrameGen();
        if (fs.state != lastState || (fs.state == kFgPaused && fs.pauseReason != lastReason)) {
            char txt[96];
            FgStateText(fs, txt, sizeof(txt));
            OLOG("FG state: %s [setting %d, game thread %.1f/s, presenter thread %.1f/s, FG proxy %.1f/s, ratio %.2f, pause reason %d]", txt,
                 fs.setting, g_st.gameThreadFps, g_st.presenterFps, g_st.proxyFps, g_st.ratio, fs.pauseReason);
            lastState = fs.state;
            lastReason = fs.pauseReason;
        }
    }
    GovTraceTick();
    {   // Tier120Floor transitions (GitHub #98): proves the 120 tier ran as the 60 tier below the floor
        static uint32_t lastOn = 0, lastEnters = 0;
        const uint32_t on = *(volatile uint32_t*)&vrr_floorOn, enters = *(volatile uint32_t*)&vrr_floorEnters;
        if (on != lastOn || enters != lastEnters) {
            OLOG("VRR Tier120Floor: %s (entries %u, rendered %.1f fps, game ticks %.1f/s, vrr tier %u cap %u)", on ? "ON - 120 tier runs as the 60 tier" : "off - re-measuring the 120 tier",
                 enters, g_st.realFps, g_st.tickFps, vrr_tier, vrr_capCur);
            lastOn = on;
            lastEnters = enters;
        }
    }
    {   // GH #155: frames the VRR fix left stock because the game overrode the tier (event / time effect), and frames whose
        // interval was clamped to the tier's longest. Stock frames below the fps setting run the game in slow motion.
        static uint32_t lastOvr = 0, lastTe = 0, lastClamp = 0;
        static uint64_t lastLost = 0;
        static int64_t lastLine = 0;
        const uint32_t ovr = *(volatile uint32_t*)&vrr_ovrFrames, te = *(volatile uint32_t*)&vrr_teFrames,
                       cl = *(volatile uint32_t*)&vrr_clampFrames, val = *(volatile uint32_t*)&vrr_ovrVal;
        const uint64_t lost = *(volatile uint64_t*)&vrr_clampLostNs;
        if ((ovr != lastOvr || cl != lastClamp) && (lastLine == 0 || Secs(now - lastLine) >= 1.0)) {
            lastLine = now;
            const uint32_t dOvr = ovr - lastOvr, dTe = te - lastTe, dCl = cl - lastClamp;
            const double lostMs = (double)(lost - lastLost) / 1e6;
            if (dOvr) OLOG("VRR override: %u frames with the game tier override (G620 %u, tier %u)%s, rendered %.1f fps, speed %.2fx", dOvr, val,
                           vrr_tier, dTe ? (dTe == dOvr ? " - kept real-time (TimeEffectArm)" : " - partly kept real-time (TimeEffectArm)")
                                         : " - ran stock (slow motion below the fps setting)",
                           g_st.realFps, g_st.speed);
            if (dCl && lostMs >= 50.0) OLOG("VRR clamp: %u long frames clamped to the tier's minimum fps, %.0f ms of game time lost", dCl, lostMs);
            lastOvr = ovr;
            lastTe = te;
            lastClamp = cl;
            lastLost = lost;
            crashreport::SetStateF("vrr overrides", "override %u (G620 %u, kept %u, arm %u) clamp %u lost %.0f ms", ovr, val, te, vrr_teArm, cl,
                      (double)lost / 1e6);
        }
    }
    g_st.winStart = now;
    g_st.dtSum = 0;
    g_st.dtN = 0;
    if (Secs(now - g_st.lastLog) >= 30.0) {
        g_st.lastLog = now;
        {
            static LONG64 lp = 0, ld = 0, lmd = 0, lmc = 0, lw = 0, lwu = 0;
            const LONG64 p = g_fgPresN, d = g_fgDrawnN, md = g_fgMissDraw, mc = g_fgMissCtx, w = g_fgLockWaits,
                         wu = g_fgLockWaitUs, wmax = InterlockedExchange64(&g_fgLockWaitMaxUs, 0);
            if (p != lp)
                OLOG("FG overlay frames (30 s, #174105): presenter %lld, overlay drawn %lld, missed %lld (draw %lld, no context %lld) | "
                     "tick lock busy %lld (waited, avg %lld us, max %lld us; before #174105 each was a frame without overlay)",
                     p - lp, d - ld, (p - lp) - (d - ld), md - lmd, mc - lmc, w - lw, (w - lw) ? (wu - lwu) / (w - lw) : 0LL, wmax);
            lp = p; ld = d; lmd = md; lmc = mc; lw = w; lwu = wu;
        }
        OLOG("stats: rendered %.1f fps, displayed %.1f fps (x%.2f, FG %s, %d chain(s)%s, threads game %.1f/s presenter %.1f/s, FG proxy %.1f/s), game ticks %.1f/s, speed %.2fx, "
             "vrr tier %u cap %u armed %u, draws %llu, skipped %llu",
             g_st.realFps, g_st.presentFps, g_st.ratio, g_st.fgActive ? "active" : "off", g_st.chains,
             presenterNow ? ", FSR presenter" : "", g_st.gameThreadFps, g_st.presenterFps, g_st.proxyFps, g_st.tickFps, g_st.speed, vrr_tier, vrr_capCur, vrr_fpsOut,
             (unsigned long long)g_st.draws, (unsigned long long)g_st.skips);
    }
}

const char* FgName(int setting) {
    switch (setting) {
        case 1: return "DLSS";
        case 2: return "FSR";
        case 3: return "XeSS";
        default: return nullptr;
    }
}

const char* FgActiveName() {
    if (g_fsrSeen) return "FSR";
    if (const char* n = FgName(ReadCfg(kRvaFrameGen))) return n;
    if (GetModuleHandleW(L"libxess_fg.dll")) return "XeSS";
    if (GetModuleHandleW(L"sl.dlss_g.dll")) return "DLSS";
    return "external";
}
