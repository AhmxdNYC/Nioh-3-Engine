// ---- frame rates --------------------------------------------------------------------------------------------------------
// The Present tool counts the Present calls of every thread and says which frames the game made and which reach the screen
// (present_abi.h N3PrRates); this keeps the newest window for the counter, the menu and the log.
int64_t g_presenterSeen = 0;   // when FidelityFX's presenter was last seen at work (0 = never)
uint64_t g_tickContext = 0;    // the drawing context these rates belong to
int64_t g_lastTick = 0;

struct Stats {  // of the newest rates window, touched in the tool's stages only
    uint32_t window = 0;
    bool haveRates = false, haveReal = false, fgActive = false;
    double realFps = 0, presentFps = 0, tickFps = 0, frameMs = 0, speed = 0, ratio = 0;
    int chains = 0;             // swapchains that presented in the last window
    double gameThreadFps = 0, presenterFps = 0;  // per-thread present rates of the last window
    double proxyFps = 0;                         // FG proxy chain presents/s (#154769)
    int64_t lastLog = 0;
    uint64_t draws = 0, skips = 0;
};
Stats g_st;

// not reset with the swapchain: FG-setting change log
int g_fgLogged = -2, g_upLogged = -2;

// The game's frame generation: its setting plus what the Present tool measures (the rule and the texts: shared/fg_state_calc.h).
fgstate::Status FrameGen() {
    fgstate::Status s;
    if (g_info.known) {
        s.setting = ReadCfg(kRvaFrameGen);
        s.upscaler = ReadCfg(kRvaUpscaler);
        if (!fgstate::TypeName(s.setting)) s.setting = -1;
        if (!fgstate::TypeName(s.upscaler)) s.upscaler = -1;
    }
    s.measured = g_st.haveRates && g_st.haveReal;
    s.active = g_st.fgActive;
    s.presenter = g_presenterSeen && Secs(Qpc() - g_presenterSeen) < 1.5;
    s.realFps = g_st.realFps;
    s.presentFps = g_st.presentFps;
    s.pauseReason = g_menu->pause_reason();
    s.state = fgstate::StateOf(s);
    return s;
}
// The setting is only the request: the engine builds the FG swapchain on its display reset (notes\frame-generation.md).
const char* FgReason(const fgstate::Status& s) {
    if (s.setting <= 0) return nullptr;
    if (!s.measured || s.active) return nullptr;
    if (s.presenter) return "FSR presenter runs but adds no frames (menu, cutscene or loading screen?)";
    switch (s.setting) {
        case 2:
            return !OnWine() ? "no FSR presenter thread: the FG swapchain was not created - see the log"
                                       : "no FSR presenter thread: FG swapchain not created (Proton/vkd3d?) - see the log";
        case 1: return "DLSS FG selected but no generated frames reach the screen - try FSR";
        default: return "XeSS FG selected but no generated frames reach the screen - try FSR";
    }
}

void UpdateStats(const N3PrFrame& f) {
    static bool proxyLogged = false;
    const int64_t now = f.qpc;
    const N3PrRates& r = *f.rates;
    if (!g_st.lastLog) g_st.lastLog = now;
    if (!r.window || r.window == g_st.window) return;
    g_st.window = r.window;
    g_st.haveReal = (f.flags & N3PR_FF_TICKS) != 0;
    if (r.presenter_recent) g_presenterSeen = now;
    g_st.tickFps = r.ticks;
    g_st.chains = r.chains;
    g_st.gameThreadFps = r.game_thread;
    g_st.presenterFps = r.presenter;
    g_st.proxyFps = r.proxy;
    g_st.realFps = r.rendered;
    g_st.presentFps = r.displayed;
    g_st.frameMs = r.rendered > 0.5 ? 1000.0 / r.rendered : 0.0;
    // game seconds per real second, from Engine Fix (0 = not there: the counter leaves it out)
    const int64_t speed = NIOH3_CORE_HAS_V4(g_info.core) && g_info.core->ctx_get ? g_info.core->ctx_get(N3CTX_EF_VRR_SPEED, 0) : 0;
    g_st.speed = (double)speed / 1000.0;
    g_st.ratio = r.ratio;
    g_st.fgActive = r.active != 0;
    if (r.presenter_recent && r.game_thread < 5.0 && r.proxy >= 5.0 && !proxyLogged) {
        proxyLogged = true;
        OLOG("FG rates: real frames counted on the FG proxy swapchain (%.1f/s), displayed %.1f/s - the game thread presents "
             "%.1f/s to the bottom chain (#154769)", r.proxy, r.displayed, r.game_thread);
    }
    g_st.haveRates = true;
    if (g_info.known) {  // the game's FG / upscaler settings: logged at the first window and whenever they change
        const int fg = ReadCfg(kRvaFrameGen), up = ReadCfg(kRvaUpscaler);
        if (fg != g_fgLogged || up != g_upLogged) {
            const char* a = fgstate::TypeName(fg);
            const char* b = fgstate::TypeName(up);
            OLOG("game settings: FRAME_GENERATION %s (%d), RESOLUTION_SCALING %s (%d)%s", a ? a : "?", fg, b ? b : "?", up,
                 g_fgLogged == -2 ? "" : " - changed");
            g_fgLogged = fg;
            g_upLogged = up;
        }
    }
    {   // FG state transitions with the reason
        static int lastState = -1, lastReason = -1;
        const fgstate::Status fs = FrameGen();
        if (fs.state != lastState || (fs.state == fgstate::kPaused && fs.pauseReason != lastReason)) {
            char txt[96];
            fgstate::StateText(fs, txt, sizeof(txt));
            OLOG("FG state: %s [setting %d, game thread %.1f/s, presenter thread %.1f/s, FG proxy %.1f/s, ratio %.2f, pause reason %d]", txt,
                 fs.setting, g_st.gameThreadFps, g_st.presenterFps, g_st.proxyFps, g_st.ratio, fs.pauseReason);
            lastState = fs.state;
            lastReason = fs.pauseReason;
        }
    }
    if (Secs(now - g_st.lastLog) >= 30.0) {
        g_st.lastLog = now;
        OLOG("stats: rendered %.1f fps, displayed %.1f fps (x%.2f, FG %s, %d chain(s)%s, threads game %.1f/s presenter %.1f/s, FG proxy %.1f/s), game ticks %.1f/s, speed %.2fx, "
             "draws %llu, skipped %llu",
             g_st.realFps, g_st.presentFps, g_st.ratio, g_st.fgActive ? "active" : "off", g_st.chains,
             r.presenter_recent ? ", FSR presenter" : "", g_st.gameThreadFps, g_st.presenterFps, g_st.proxyFps, g_st.tickFps, g_st.speed,
             (unsigned long long)g_st.draws, (unsigned long long)g_st.skips);
    }
}

const char* FgActiveName() {
    if (g_presenterSeen) return "FSR";
    if (const int v = ReadCfg(kRvaFrameGen); v > 0 && fgstate::TypeName(v)) return fgstate::TypeName(v);
    if (GetModuleHandleW(L"libxess_fg.dll")) return "XeSS";
    if (GetModuleHandleW(L"sl.dlss_g.dll")) return "DLSS";
    return "external";
}
