// ---- per-present processing -----------------------------------------------------------------------------------------------
struct Rates {
    ULONGLONG t0 = 0;
    long w3 = 0, l1 = 0, fg = 0;
    uint32_t kk = 0, ks = 0;
    double rW3 = -1, rL1 = -1, rFg = -1, rKk = -1, rKs = -1;
    // experimental
    long w6 = 0, w6s = 0;
    long long w6t = 0;
    uint32_t pps = 0, m1r = 0, x1s = 0;
    uint64_t fh = 0, fm = 0, e1s = 0;
    double rW6 = 0, w6Us = 0, rPps = 0, fpcPct = -1, rM1 = 0, rX1 = 0, rE1 = 0;
    long gf = 0;
    long long gft = 0;
    double rGf = 0, gfUs = 0;
    long long wgs = 0;
    long ds = 0;
    double rWg = 0, rDs = 0;
};
Rates g_rates;
ULONGLONG g_lastOwnPad = 0, g_lastOwnPadScan = 0, g_lastOwnKey = 0;
bool g_ownConnected[4] = {};
bool g_loggedPadFallback = false, g_loggedKeyFallback = false;

// pause detection
uint8_t g_stopFlags = 0xFF;     // last logged value
int g_stopLogs = 0;
uint32_t g_lastFrame = 0;
ULONGLONG g_frameAdvAt = 0, g_pauseCandSince = 0;
bool g_paused = false;

template <class T>
T ReadPtr(volatile T* p) { return p ? *p : T(); }

// SampleRates: the host counters' new base for the next rate window
static __forceinline void SampleSnap(Rates& r) {
    r.w6 = ReadPtr(g_host.w6Waits);
    r.w6t = ReadPtr(g_host.w6Ticks);
    r.pps = ReadPtr(g_host.ppSkipped);
    r.fh = ReadPtr(g_host.fpcHits);
    r.fm = ReadPtr(g_host.fpcMisses);
    r.m1r = ReadPtr(g_host.m1Refresh);
    r.x1s = ReadPtr(g_host.x1Skip);
    r.e1s = ReadPtr(g_host.e1Skip);
    r.gf = ReadPtr(g_host.gfWaits);
    r.gft = ReadPtr(g_host.gfTicks);
    r.wgs = ReadPtr(g_host.wgSkipped);
    r.ds = ReadPtr(g_host.dsWaits);
}

void SampleRates(ULONGLONG t) {
    Rates& r = g_rates;
    const long w3 = ReadPtr(g_host.w3Count), l1 = ReadPtr(g_host.l1Count), fg = ReadPtr(g_host.fgCount);
    const uint32_t kk = ReadPtr(g_host.wkKept), ks = ReadPtr(g_host.wkSkipped);
    if (r.t0 && t - r.t0 >= 1000) {
        const double s = (double)(t - r.t0) / 1000.0;
        r.rW3 = (double)(w3 - r.w3) / s;
        r.rL1 = (double)(l1 - r.l1) / s;
        r.rFg = (double)(fg - r.fg) / s;
        r.rKk = (double)(uint32_t)(kk - r.kk) / s;
        r.rKs = (double)(uint32_t)(ks - r.ks) / s;
        const long w6 = ReadPtr(g_host.w6Waits);
        const long long w6t = ReadPtr(g_host.w6Ticks);
        static LARGE_INTEGER qf = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f; }();
        r.rW6 = (double)(w6 - r.w6) / s;
        r.w6Us = w6 > r.w6 ? (double)(w6t - r.w6t) * 1e6 / (double)qf.QuadPart / (double)(w6 - r.w6) : 0.0;
        r.rPps = (double)(uint32_t)(ReadPtr(g_host.ppSkipped) - r.pps) / s;
        const uint64_t fh = ReadPtr(g_host.fpcHits) - r.fh, fm = ReadPtr(g_host.fpcMisses) - r.fm;
        r.fpcPct = fh + fm ? 100.0 * (double)fh / (double)(fh + fm) : -1;
        r.rM1 = (double)(uint32_t)(ReadPtr(g_host.m1Refresh) - r.m1r) / s;
        r.rX1 = (double)(uint32_t)(ReadPtr(g_host.x1Skip) - r.x1s) / s;
        r.rE1 = (double)(ReadPtr(g_host.e1Skip) - r.e1s) / s;
        const long gfw = ReadPtr(g_host.gfWaits);
        r.rGf = (double)(gfw - r.gf) / s;
        r.gfUs = gfw > r.gf ? (double)(ReadPtr(g_host.gfTicks) - r.gft) * 1e6 / (double)qf.QuadPart / (double)(gfw - r.gf) : 0.0;
        r.rWg = (double)(ReadPtr(g_host.wgSkipped) - r.wgs) / s;
        r.rDs = (double)(ReadPtr(g_host.dsWaits) - r.ds) / s;
    } else if (r.t0) {
        return;
    }
    SampleSnap(r);
    r.t0 = t;
    r.w3 = w3;
    r.l1 = l1;
    r.fg = fg;
    r.kk = kk;
    r.ks = ks;
}

bool ForegroundIsGame() {
    HWND w = GetForegroundWindow();
    DWORD pid = 0;
    if (w) GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId();
}

void OwnPolling(ULONGLONG t) {
    // controller: only when the game's own XInputGetState calls are not reaching us
    // open menu: take over after 100 ms, not 500 - g_padHeld goes stale after 300 ms, before the 400 ms first repeat, so a held pad never repeated while the game was not polling
    if (g_xiOwn && t - (ULONGLONG)g_lastPadFeed > (g_open ? 100u : 500u) && t - g_lastOwnPad >= 16) {
        if (!g_loggedPadFallback) {
            g_loggedPadFallback = true;
            MLOG("controller: %s - polling XInput ourselves (the game will also see menu button presses)",
                 g_padHooked ? "the game has not polled its pad for 0.5 s" : "the game's XInputGetState is not hooked");
        }
        g_lastOwnPad = t;
        const bool scan = t - g_lastOwnPadScan >= 2000;  // empty slots are expensive on Windows: probe them every 2 s
        if (scan) g_lastOwnPadScan = t;
        for (DWORD i = 0; i < 4; ++i) {
            if (!g_ownConnected[i] && !scan) continue;
            XINPUT_STATE st{};
            g_ownConnected[i] = g_xiOwn(i, &st) == ERROR_SUCCESS;
            if (g_ownConnected[i]) PadFeedSafe(i, &st, true);
        }
    }
    // keyboard: only when the DirectInput hook has not seen a keyboard read for 0.5 s
    if (t - (ULONGLONG)g_lastKeyFeed > 500 && t - g_lastOwnKey >= 16) {
        if (!g_loggedKeyFallback) {
            g_loggedKeyFallback = true;
            MLOG("keyboard: %s - polling GetAsyncKeyState (the game will also see menu key presses)",
                 g_keyHooked ? "no DirectInput keyboard read for 0.5 s" : "DirectInput is not hooked");
        }
        g_lastOwnKey = t;
        uint8_t keys[256] = {};
        bool any = false;
        if (g_cfg.vk && (GetAsyncKeyState((int)g_cfg.vk) & 0x8000)) keys[g_cfg.dik] = 0x80, any = true;
        if (g_cfg.ovVk && (GetAsyncKeyState((int)g_cfg.ovVk) & 0x8000)) keys[g_cfg.ovDik] = 0x80, any = true;
        if (g_open || g_promptOn)
            for (const NavKey& k : kNavKeys)
                if (k.dik != 0x9C && (GetAsyncKeyState((int)k.vk) & 0x8000)) keys[k.dik] = 0x80, any = true;
        if (any && !ForegroundIsGame()) memset(keys, 0, sizeof(keys));
        KeyFeedSafe(keys, true);
    }
}

bool g_menuSigOk = false;     // the two "menu open" getters verified (bytes) at Configure
bool g_menuShown = false, g_stopPaused = false;
ULONGLONG g_menuSince = 0, g_menuLastOpen = 0;
int g_menuLogged = -1, g_menuLogs = 0;

// the game's own getters, called on the Present thread inside SEH (tiny virtual-call wrappers that only read UI state)
bool CallGameBool(uint32_t rva) {
    __try {
        return reinterpret_cast<unsigned char (*)()>(g_host.base + Grva(rva))() != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_menuSigOk = false;
        return false;
    }
}

bool g_ctlSigOk = false;      // the control-off manager anchor verified at Configure (#137478)
menurepeat::Debounce g_ctlDeb;
uint32_t g_ctlLogged = 0xFFFFFFFFu;
int g_ctlLogs = 0;
volatile LONG g_ctlOff = 0;    // vpad state / tests: 1 = the game holds a control-off reason (debounced)

// #192: the game's input-block list. SetInputBlock 0x3AA368 -> 0x9EA884 adds {u32 screenId, u32 type} entries to
// [[4B5A7C8]+0x4E0]+0xF0..+0xF8 (type 0 removes an id); 0x438604 clears every gameplay key while that list is not empty, so the
// field takes the pad again the moment it empties. Live (#165444): it empties ~0.5 s BEFORE the menu signal 5A37D4 drops, and a
// held stick's D-pad pulse in that gap fired a soul core 32-75 ms later. Logged on change: count + the first 6 entries.
constexpr uint32_t kRvaSetInputBlock = 0x3AA368, kRvaInputBlockAdd = 0x9EA884, kRvaKeyGate = 0x438617;
const uint8_t kSetInputBlockHead[] = {0x8B, 0xC1, 0x44, 0x8B, 0xC2, 0x48, 0x8B, 0x0D};  // + rel32 to the input manager global
const uint8_t kSetInputBlockTail[] = {0x8B, 0xD0, 0x48, 0x81, 0xC1, 0xE0, 0x04, 0x00, 0x00, 0xE9};
const uint8_t kInputBlockAddBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x4C, 0x8D, 0x91, 0xF0, 0x00, 0x00, 0x00, 0x8B, 0xDA, 0x4C, 0x8B, 0xC9};
const uint8_t kKeyGateBytes[] = {0x48, 0x8B, 0x81, 0xF8, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xF9, 0x48, 0x39, 0x81, 0xF0, 0x00, 0x00, 0x00};
const uint8_t kKeyGateBytesDlc2[] = {0x48, 0x8B, 0x81, 0xF8, 0x00, 0x00, 0x00, 0x4C, 0x8B, 0xC1, 0x48, 0x39, 0x81, 0xF0, 0x00, 0x00, 0x00};
bool g_blkProbeOk = false;
menurepeat::MenuBlockSeen g_blkSeen;  // #168467: the open menu has put an entry in the list (an empty list means closing only then)
bool g_blkStickType = false;  // #196 an entry of type 6 (map) is in the list: the left stick goes to the game
int g_blkStickLogs = 0;
long long g_blkCount = -1;  // entries in the list at the last poll; -1 = unreadable (the stick gate then falls back to the menu signal)
uint8_t** g_inputMgrGlobal = nullptr;
uint64_t g_blkLastSig = ~0ull;
int g_blkLogs = 0;

bool InitInputBlockProbe() {
    const bool keyGateOk = BytesAt(kRvaKeyGate, kKeyGateBytes, sizeof(kKeyGateBytes)) ||
                           BytesAt(kRvaKeyGate, kKeyGateBytesDlc2, sizeof(kKeyGateBytesDlc2));
    if (!BytesAt(kRvaSetInputBlock, kSetInputBlockHead, sizeof(kSetInputBlockHead)) ||
        !BytesAtOff(kRvaSetInputBlock, 12, kSetInputBlockTail, sizeof(kSetInputBlockTail)) ||
        !BytesAt(kRvaInputBlockAdd, kInputBlockAddBytes, sizeof(kInputBlockAddBytes)) || !keyGateOk)
        return false;
    const uint32_t r = Grva(kRvaSetInputBlock);
    if (!r) return false;
    __try {
        uint8_t* at = g_host.base + r;
        const int32_t rel = *reinterpret_cast<int32_t*>(at + 8);
        g_inputMgrGlobal = reinterpret_cast<uint8_t**>(at + 12 + rel);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    // #anybuild: the rel32 changes with the game build; it must point into the image's .data (the input manager global)
    uintptr_t lo = 0, hi = 0;
    if (!DataSection(lo, hi) || (uintptr_t)g_inputMgrGlobal < lo || (uintptr_t)g_inputMgrGlobal + sizeof(void*) > hi) {
        g_inputMgrGlobal = nullptr;
        return false;
    }
    return true;
}

void ReadInputBlocks() {
    g_blkCount = -1;
    if (!g_blkProbeOk) { g_blkStickType = false; return; }
    uint32_t e[12] = {};
    long long n = -1;
    bool stickType = false;
    __try {
        uint8_t* mgr = *g_inputMgrGlobal;
        if (mgr) {
            const uint8_t* b = *reinterpret_cast<uint8_t**>(mgr + 0x5D0);
            const uint8_t* en = *reinterpret_cast<uint8_t**>(mgr + 0x5D8);
            n = (b && en >= b) ? (en - b) / 8 : 0;
            for (long long i = 0; i < n && i < 6; ++i) memcpy(&e[i * 2], b + i * 8, 8);
            for (long long i = 0; i < n && i < 256 && !stickType; ++i) {  // #196 every entry, not only the 6 logged
                uint32_t pair[2];
                memcpy(pair, b + i * 8, 8);
                stickType = menurepeat::InputBlocksHaveType(pair, 1, menurepeat::kInputBlockStickType);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_blkProbeOk = false;
        g_blkStickType = false;
        MLOG("game input-block list unreadable (fault: off, stick D-pad gate falls back to the menu signal)");
        return;
    }
    g_blkCount = n;
    if (stickType != g_blkStickType) {
        g_blkStickType = stickType;
        if (g_blkStickLogs < 200) {
            if (stickType) {
                MLOG("left stick passed through (input block type %u)", menurepeat::kInputBlockStickType);
                MLOG("left stick D-pad pulses off (input block type %u)", menurepeat::kInputBlockStickType);
            }
            else MLOG("left stick pass-through ended (no input block type %u)", menurepeat::kInputBlockStickType);
        }
        ++g_blkStickLogs;
    }
    if (g_blkLogs >= 600) return;
    uint64_t sig = static_cast<uint64_t>(n) * 0x9E3779B97F4A7C15ull;
    for (int i = 0; i < 12; ++i) sig = (sig ^ e[i]) * 0x100000001B3ull;
    if (sig == g_blkLastSig) return;
    g_blkLastSig = sig;
    ++g_blkLogs;
    char list[160] = {};
    size_t w = 0;
    for (long long i = 0; i < n && i < 6 && w < sizeof(list) - 24; ++i)
        w += static_cast<size_t>(snprintf(list + w, sizeof(list) - w, " %X/%u", e[i * 2], e[i * 2 + 1]));
    MLOG("game input blocks n=%lld%s%s%s", n, list, n > 6 ? " ..." : "", g_blkLogs == 600 ? " (no further block lines)" : "");
}

// manager+0x34 (aggregate) and the active primary reasons (for the log); false = unreadable (signal treated as off)
bool ReadControlOff(uint32_t& agg, uint8_t& r30, char* list, size_t n) {
    uint64_t m = 0, prim = 0, cnt = 0;
    agg = 0; r30 = 0;
    if (list && n) list[0] = 0;
    if (!Rd(g_host.base + Grva(kRvaCtlMgrPtr), m) || m < 0x10000) return false;
    const uint8_t* M = reinterpret_cast<const uint8_t*>((uintptr_t)m);
    if (!Rd(M + kOffCtlAggregate, agg) || !Rd(M + kOffCtlReason, r30)) return false;
    if (list && n && agg && Rd(M + kOffCtlPrimary, prim) && Rd(M + kOffCtlCount, cnt) && prim >= 0x10000 && cnt && cnt <= 256) {
        const uint8_t* P = reinterpret_cast<const uint8_t*>((uintptr_t)prim);
        for (uint64_t i = 0; i < cnt; ++i) {
            uint8_t k = 0, a = 0;
            if (!Rd(P + 2 * i, k) || !Rd(P + 2 * i + 1, a)) break;
            if (a) { char one[6]; snprintf(one, sizeof(one), " %02X", k); strncat_s(list, n, one, _TRUNCATE); }
        }
    }
    return true;
}

// PauseDetect helpers (split #161977)
static __forceinline void PauseReadFlags(ULONGLONG t, uint64_t& gp, uint8_t& flags, bool& haveFlags) {
    if (Rd(g_host.base + Grva(kRvaFrameMgrPtr), gp) && gp >= 0x10000) {
        const uint8_t* G = reinterpret_cast<const uint8_t*>((uintptr_t)gp);
        uint8_t b[6] = {};
        uint32_t fc = 0;
        haveFlags = true;
        for (int i = 0; i < 6; ++i)
            if (!Rd(G + kOffStopFlags + i, b[i])) haveFlags = false;
        if (haveFlags && !Rd(G + kOffFrameCounter, fc)) haveFlags = false;
        if (haveFlags) {
            for (int i = 0; i < 6; ++i)
                if (b[i]) flags |= (uint8_t)(1u << i);
            if (flags != g_stopFlags) {  // diagnostic: tells from the first log which byte the pause menu sets
                if (g_stopLogs < 200) {
                    char list[48] = "";
                    for (int i = 0; i < 6; ++i)
                        if (flags & (1u << i)) {
                            char one[8];
                            snprintf(one, sizeof(one), " %X", (unsigned)(kOffStopFlags + i));
                            strncat_s(list, one, _TRUNCATE);
                        }
                    MLOG("engine stop flags (G+588..58D) now:%s%s", flags ? list : " none", ++g_stopLogs == 200 ? " (no further stop-flag lines)" : "");
                }
                g_stopFlags = flags;
            }
            if (fc != g_lastFrame) {
                g_lastFrame = fc;
                g_frameAdvAt = t;
            }
        }
    }
}
static void PauseMenuSignal(bool& menuNow) {
    if (g_menuSigOk) {
        const bool a = CallGameBool(kRvaMenuA), bb = g_menuSigOk && CallGameBool(kRvaMenuB);
        menuNow = a || bb;
        const int code = (a ? 1 : 0) | (bb ? 2 : 0);
        if (code != g_menuLogged) {
            if (g_menuLogs < 200)
                MLOG("game menu signal now %s (5A37D4=%d D63C0=%d)%s", code ? "OPEN" : "closed", a ? 1 : 0, bb ? 1 : 0,
                     ++g_menuLogs == 200 ? " (no further lines)" : "");
            g_menuLogged = code;
        }
    }
}
static void PauseControlOff(bool& ctlNow, uint32_t& ctlAgg) {
    if (g_ctlSigOk) {
        uint8_t r30 = 0;
        char list[96];
        const bool ok = ReadControlOff(ctlAgg, r30, list, sizeof(list));
        ctlNow = menurepeat::ControlOff(ok, ctlAgg);
        if (ok) {
            if (ctlAgg != g_ctlLogged) {
                if (g_ctlLogs < 200)
                    MLOG("game control-off now %s (mask %X, reason30 %02X, active:%s) - menu gate %s%s", ctlAgg ? "ON" : "off", ctlAgg, r30,
                         list[0] ? list : " none", ctlNow ? "on (player control bit 0 set)" : ctlAgg ? "off (bit 0 clear: the player keeps control, #183)" : "off",
                         ++g_ctlLogs == 200 ? " (no further lines)" : "");
                g_ctlLogged = ctlAgg;
            }
        }
    }
}
static void PauseGateSnapshot(bool ctlShown, uint32_t ctlAgg) {
    // #183: the report snapshot shows which game signal holds the gate (the change lines above are capped at 200 per session)
    static int lastGate = -1;
    static uint32_t lastAgg = 0xFFFFFFFFu;
    const int gate = (g_menuShown ? 1 : 0) | (g_stopPaused ? 2 : 0) | (ctlShown ? 4 : 0) | (g_gameMenuStick ? 8 : 0);
    if (gate != lastGate || ctlAgg != lastAgg) {
        lastGate = gate; lastAgg = ctlAgg;
        crashreport::SetStateF("game menu gate", "%s (menu signal %d, time stop %d, control-off %d mask %X, stick held %d)",
                               g_gameMenuOpen ? "ON" : "off", g_menuShown ? 1 : 0, g_stopPaused ? 1 : 0, ctlShown ? 1 : 0, ctlAgg,
                               g_gameMenuStick ? 1 : 0);
    }
}
// Outfits tab (menu/outfits.h): publish the safety signals while a pick is pending; the game thread (outfits::GameTick via
// the gametick hook) applies it on the first safe frame once the previous look change has finished loading. Needs the
// game's menu and control-off signals (PauseDetect), so it only runs where those were verified (#anybuild: any build whose
// pause-detection addresses were found by pattern, g_anyb.pause, and whose control-off code passed its byte check, g_ctlSigOk).
static bool OutfitsSignals() { return g_anyb.pause && g_host.base && g_ctlSigOk; }
static void OutfitsEnsure() {
    outfits::g_log = g_host.log;
    outfits::Resolve(g_host.base, OutfitsSignals() ? g_host.findSig : nullptr);
}
static void OutfitsTick(ULONGLONG t) {
    outfits::g_ensure = &OutfitsEnsure;
    outfits::FlushState();
    if (!outfits::g_pending) return;
    const bool signals = OutfitsSignals();
    OutfitsEnsure();
    if (!signals || !outfits::g_sitesOk) {
        outfits::Drop("Outfits are not available on this game version");
        return;
    }
    if (!g_host.gameTick || !g_host.gameTick(&outfits::GameTick)) {
        outfits::Drop("Outfits are not available on this game version (no game-thread hook)");
        return;
    }
    outfits::Gate g;
    g.sitesOk = signals;
    g.gameMenu = g_gameMenuOpen != 0;
    g.controlOff = g_ctlOff != 0;
    g.online = !g_host.onlineNow || g_host.onlineNow();  // no detector: treat as online (never change the look)
    // Soul Cores stamps soulcores.pad_block while a form hides the pad (shared/session_ctx.h; 2.0.28: no Soul Cores export)
    g.soulCoreForm = N3SessStampLive(CoreCtxGet(N3CTX_SC_PAD_BLOCK), GetTickCount64(), N3SESS_PADBLOCK_MS) != 0;
    outfits::PublishGate(g, g_host.playerNow ? g_host.playerNow() : -1, t);
}
void PauseDetect(ULONGLONG t) {
    if (!g_anyb.pause || !g_host.base) return;
    uint64_t gp = 0;
    uint8_t flags = 0;
    bool haveFlags = false;
    PauseReadFlags(t, gp, flags, haveFlags);
    // stop-flag path (58B / 58C stop game time; kept as the fallback signal)
    constexpr uint8_t kHard = 0x23;  // 588, 589, 58D: shutdown / system stops - never show the hint for those
    const bool cand = haveFlags && (flags & g_cfg.pauseMask) && !(flags & kHard & ~g_cfg.pauseMask) && t - g_frameAdvAt < 300;
    if (!cand) {
        g_pauseCandSince = 0;
        g_stopPaused = false;
    } else {
        if (!g_pauseCandSince) g_pauseCandSince = t;
        if (!g_stopPaused && t - g_pauseCandSince >= 250) g_stopPaused = true;
    }
    // the game's own "a menu is open" signal (the one its frame generation uses to pause itself)
    bool menuNow = false;
    PauseMenuSignal(menuNow);
    ReadInputBlocks();  // #192 the field's own pad gate (stick D-pad pulses)
    if (menuNow) {
        if (!g_menuSince) g_menuSince = t;
        g_menuLastOpen = t;
    } else {
        g_menuSince = 0;
    }
    g_menuShown = (g_menuSince && t - g_menuSince >= 120) || (g_menuShown && t - g_menuLastOpen < 150);
    g_pauseReason = PauseReasonOf(g_menuShown, g_stopPaused, haveFlags && (flags & 0x04));  // GH #297: a level load wins (pause_reason_calc.h)
    // #137478: menus that keep game time running (shrine, blacksmith) raise neither signal above, but they take control from the
    // player. #183: only the control-off bit the game's own getter reads (bit 0) counts; gameplay keeps other reasons on (menurepeat.h).
    bool ctlNow = false;
    uint32_t ctlAgg = 0;
    PauseControlOff(ctlNow, ctlAgg);
    const bool ctlShown = g_ctlDeb.Update(ctlNow, t);
    g_ctlOff = ctlShown ? 1 : 0;
    g_gameMenuOpen = (g_menuShown || g_stopPaused || ctlShown) ? 1 : 0;
    g_gameMenuLive = menurepeat::StickPulseLive(menuNow, g_blkCount, g_blkSeen.Update(menuNow, g_blkCount), g_stopPaused, ctlNow, g_blkStickType) ? 1 : 0;  // #192 stick D-pad pulses stop the moment the field takes the pad
    g_ovMenuGate = (g_menuShown || ctlShown) ? 1 : 0;  // #156832: a stop flag alone is not a menu (Practice freeze F9 raises 58B too)  // #137071 hold-repeat gate (pad thread)
    g_gameMenuStick = menurepeat::StickHeldBack(g_menuShown, g_stopPaused, g_blkStickType) ? 1 : 0;  // #140978 / #196 left stick centred for the game (pad thread)
    PauseGateSnapshot(ctlShown, ctlAgg);
    const bool useMenu = g_cfg.pauseSrc != 1 && g_menuSigOk, useStop = g_cfg.pauseSrc != 0 || !g_menuSigOk;
    g_paused = (useMenu && g_menuShown) || (useStop && g_stopPaused);
}

// Direct settings sliders have no modal edit session. While a value is being
// adjusted/accepted, consume Y without closing. Hosted modal editors advertise
// Editing; outstanding provider actions also retain input ownership.
bool TryPadHome(uint32_t pressed) {
    if (!g_open || !(pressed & N_HOME)) return false;
    CloseRematchHostPage();
    EnterFirstTab();
    for (auto& repeat : g_rep) repeat = 0;
    return true;
}

bool TryPadClose(uint32_t pressed, ULONGLONG now) {
    if(!g_open || !(pressed & N_CLOSE))return false;
    uint32_t editing=pressed & (N_LEFT|N_RIGHT|N_OK);
    for(int i=0;i<4;++i)
        if(now-(ULONGLONG)g_padHeldAt[i]<300)editing |= PadNav((uint32_t)g_padHeld[i]) & (N_LEFT|N_RIGHT|N_OK);
    if(now-(ULONGLONG)g_keyHeldAt<300)editing |= KeyNav((uint32_t)g_keyHeld) & (N_LEFT|N_RIGHT|N_OK);
    if(editing || (g_rematchPage && (g_rematchAwait || (g_rematchView.flags & rmb::Editing))))return true;
    Close("Y / Triangle");return true;
}

void RowLabel(int id, char* out, int cap) {
    if (!out || cap < 1) return;
    if (id >= 0 && id < kCount) snprintf(out, (size_t)cap, "%s", kItems[id].plain);
    else if (secs::IsRow(id)) { const N3SectionRow* r = secs::RowOf(id); snprintf(out, (size_t)cap, "%s", r ? r->label : "row"); }
    else if (id == kBackRow) snprintf(out, (size_t)cap, "Back");
    else if (id == kModMenuRow) snprintf(out, (size_t)cap, "Mod menu");
    else if (id == kCloseTopRow) snprintf(out, (size_t)cap, "Close");
    else if (id == kReportRow) snprintf(out, (size_t)cap, "Report");
    else if (id == kRematchRow) snprintf(out, (size_t)cap, "Boss Matches");
    else if (id == kBossRushRow) snprintf(out, (size_t)cap, "Boss Rush");
    else if (id == kFrameMeterTabRow) snprintf(out, (size_t)cap, "Frame Meter");
    else if (id == kColorFiltersTabRow) snprintf(out, (size_t)cap, "Color Filter");
    else if (id == kCamKiTabRow) snprintf(out, (size_t)cap, "Camera Customization");
    else if (id == kPracticeRow) snprintf(out, (size_t)cap, "Training");
    else if (id == kPlayerRow) snprintf(out, (size_t)cap, "Player");
    else if (id == kQolTabRow) snprintf(out, (size_t)cap, "QoL Settings");
    else if (id == kPtclTabRow) snprintf(out, (size_t)cap, "Particles");
    else if (id == kHotkeysTabRow) snprintf(out, (size_t)cap, "Active Hotkeys");
    else if (id == kOutfitsTabRow) snprintf(out, (size_t)cap, "Outfits");
    else if (id == kOutfitOrigRow) snprintf(out, (size_t)cap, "Original look");
    else if (id >= kOutfitRowFirst && id < kOutfitRowFirst + kOutfitRowMax) {
        const int idx = id - kOutfitRowFirst;
        snprintf(out, (size_t)cap, "%s", idx < outfits::g_count ? outfits::g_list[idx].name : "outfit");
    }
    else if (id >= kOutfitSecFirst && id < kOutfitSecFirst + kOutfitSecMax) snprintf(out, (size_t)cap, "%s", outfits::SectionName(id - kOutfitSecFirst));
    else if (id >= kOutfitSlotOrigFirst && id < kOutfitSlotOrigFirst + 5) snprintf(out, (size_t)cap, "Original %s", outfits::SectionName(1 + id - kOutfitSlotOrigFirst));
    else if (id >= kOutfitPieceFirst && id < kOutfitPieceFirst + kOutfitPieceMax) {
        const int g = (id - kOutfitPieceFirst) / kOutfitRowMax, idx = (id - kOutfitPieceFirst) % kOutfitRowMax;
        snprintf(out, (size_t)cap, "%s%s%s", idx < outfits::g_count ? outfits::g_list[idx].name : "outfit", g < 5 ? " - " : "", g < 5 ? outfits::SectionName(1 + g) : "");
    }
    else if (id >= kHotkeyRowFirst && id < kHotkeyRowFirst + kHotkeyRowMax) {
        const int idx = id - kHotkeyRowFirst;
        snprintf(out, (size_t)cap, "%s", idx < hotkeys::Count() ? hotkeys::g_entries[idx].action.c_str() : "hotkey");
    }
    else if (id == kResetPageRow) snprintf(out, (size_t)cap, "Reset to defaults");
    else if (id == kShareDataRow) snprintf(out, (size_t)cap, "Share data");
    else if (id == kModsTabRow || (id >= kModTabFirst && id < kModTabFirst + kModTabMax)) snprintf(out, (size_t)cap, "%s", TabName(id));  // TASK #197309
    else if (id >= kModsOnFirst && id < kModsOnFirst + kModsOnMax)
        snprintf(out, (size_t)cap, "%s", id - kModsOnFirst < (int)modtabs::g_names.size() ? modtabs::Disp(id - kModsOnFirst) : "mod");
    else if (id >= kModItemFirst && id < kModItemFirst + kModItemMax) {
        const int r = id - kModItemFirst;
        const bool ok = g_modTab >= 0 && g_modTab < (int)modtabs::g_tabs.size() && r < (int)modtabs::g_tabs[g_modTab].m.rows.size();
        snprintf(out, (size_t)cap, "%s", ok ? modtabs::g_tabs[g_modTab].m.rows[r].label.c_str() : "row");
    }
    else if (id == kModPageRow) { const N3PageProvider* p = ModTabProvider(g_modTab); snprintf(out, (size_t)cap, "%s", p && p->title ? p->title : "page"); }
    else if (id == kPatchNotesRow) snprintf(out, (size_t)cap, "Patch notes");
    else if (id >= kPatchRelFirst && id < kPatchRelFirst + patchnotes::kReleaseN) snprintf(out, (size_t)cap, "%s", patchnotes::kReleases[id - kPatchRelFirst].tag);
    else if (id >= kPatchLineFirst && id < kPatchLineFirst + kPatchLineMax) snprintf(out, (size_t)cap, "line %d", id - kPatchLineFirst + 1);
    else if (id >= kPageRow && id < kPageRow + pCount) snprintf(out, (size_t)cap, "%s", PageName(id - kPageRow));
    else snprintf(out, (size_t)cap, "row");
}

void ChangeLogged(int id, int dir) {
    char oldv[48], newv[48], lab[64];
    uint32_t vc = 0;
    Value(id, oldv, sizeof oldv, vc);
    Change(id, dir);
    Value(id, newv, sizeof newv, vc);
    if (strcmp(oldv, newv) == 0) return;
    RowLabel(id, lab, (int)sizeof lab);
    inputlog::NoteMenu("value", PageName(g_pages.page), lab, oldv, newv);
}

void NoteSelection() {
    static int prev = -99999;
    static int host = 0;
    const int nowHost = g_rematchPage ? (g_hostTab == kPlayerRow ? 3 : g_hostTab == kPracticeRow ? 2 : 1) : 0;
    if (nowHost != host) {
        host = nowHost;
        if (nowHost) inputlog::NoteMenu("page", nowHost == 3 ? "Player" : nowHost == 2 ? "Training" : "Boss Matches", "", "", "");
    }
    if (!g_open) { prev = -99999; return; }
    if (g_sel == prev) return;
    prev = g_sel;
    char lab[64];
    RowLabel(g_sel, lab, (int)sizeof lab);
    inputlog::NoteMenu("row", PageName(g_pages.page), lab, "", "");
}

// Up/Down/Left/Right: the edge, then (held pad / key) the first repeat after 400 ms and every 90 ms. Shared by the mod menu and the
// hosted Boss Match pages. Returns the directions to act on now.
static const uint32_t kNavDirs[4] = {N_UP, N_DOWN, N_LEFT, N_RIGHT};
uint32_t NavRepeat(uint32_t pressed, ULONGLONG t) {
    uint32_t held = 0;
    for (int i = 0; i < 4; ++i)
        if (t - (ULONGLONG)g_padHeldAt[i] < 300) held |= PadNav((uint32_t)g_padHeld[i]);
    if (t - (ULONGLONG)g_keyHeldAt < 300) held |= KeyNav((uint32_t)g_keyHeld);
    // Scrolling owns the vertical axis for the whole hold, not just its repeat frames.
    // Staggered diagonal holds otherwise interleave Left/Right edits between Up/Down
    // repeats (e.g. marking every boss passed). Clear those repeat timers below too,
    // so releasing vertical does not turn the remaining horizontal hold into an edit.
    if ((pressed | held) & (N_UP | N_DOWN)) {
        pressed &= ~(N_LEFT | N_RIGHT);
        held &= ~(N_LEFT | N_RIGHT);
    }
    uint32_t acts = 0;
    for (int d = 0; d < 4; ++d) {
        if (pressed & kNavDirs[d]) {
            acts |= kNavDirs[d];
            g_rep[d] = t + 400;  // first repeat after 400 ms, then every 90 ms
        } else if ((held & kNavDirs[d]) && g_rep[d] && t >= g_rep[d]) {
            acts |= kNavDirs[d];
            g_rep[d] = t + 90;
        } else if (!(held & kNavDirs[d])) {
            g_rep[d] = 0;
        }
    }
    return acts;
}

static void CaptureRematchAction();
static void CloseRematchAction();
static bool DrainMouseHostSteps();
static bool HandleMouse(float mx, float my, bool lClick, bool rClick, int wheelSteps, bool moved, ULONGLONG t, bool allowActions = true);
static void PollMouse(ULONGLONG t, bool allowActions);

void PromptTick(ULONGLONG t);      // menu/overlayprompt.h
void OverlayKeyTick(ULONGLONG t);

void OnPresentImpl() {
    if (!g_btnStyleChecked) RefreshButtonStyle();  // UO #10: first frame, pad glyphs for the overlays too
    hudhide::Sync();
    hudhide::SyncIds();
    static bool hudLogged = false;
    if (!hudLogged) {
        hudLogged = true;
        if (g_log) g_log("HUD patterns: master=%p call=%p target=%p weaponsId=%u weaponIconId=%u soulCoresId=%u",
            hudhide::g_master, hudhide::g_call, hudhide::g_target,
            (unsigned)hudhide::g_weaponsId, (unsigned)hudhide::g_weaponIconId, (unsigned)hudhide::g_soulCoresId);
    }
    savefiles::Poll();
    if(savefiles::TakeMenuCloseRequest()&&g_open)Close("live title reset");
    if((g_pages.page==pSaveFiles||g_pages.page==pSaveActions)&&!savefiles::Pending()&&!savefiles::Allowed()){EnterFirstTab();g_saveConfirm=0;}
    const ULONGLONG t = Now();
    g_rematchRendererTick.store(t); // resolver may attach only after an actual usable Present
    // No hosted page on screen: Boss Rematch's bridge is the home host again (it may open its own page from the Return object).
    if (!g_rematchPage && !g_rematchAwait && g_activeHost >= 0) ActivateHost(-1);
    else if (!g_rematchPage && g_activeHost < 0 && !g_rematchSession.load() && g_legacySession.load()) ActivateHost(-1);
    const bool rematchReady = RefreshRematchHost(t);
    if (g_rematchPage && g_hostPendingAct) {  // a provider attached a moment ago: post its open once it has a snapshot
        if (rematchReady && PostRematchAction(g_hostPendingAct)) g_hostPendingAct = 0;
        else if (t >= g_hostPendingUntil) { MLOG("page provider: no first snapshot in 1.5 s, tab closed"); g_hostPendingAct = 0; CloseRematchHostPage(); }
    }
    if((g_rematchView.flags & rmb::CoverActive) &&
       !(g_rematchView.coverToken==g_coverTombstone.load() && g_rematchView.session==g_coverTombstoneSession.load())) {
        const bool captureHooks=(g_padHooked || !ControllerFeaturesOn()) && g_keyHooked && !g_disabled;
        if(g_coverToken.load()!=g_rematchView.coverToken) {
            g_coverPresented=0;g_coverCancel=false;g_coverToken=g_rematchView.coverToken;g_coverArmedAt=t;g_toggleReq=0;g_pressed=0;for(auto& repeat:g_rep)repeat=0;
        }
        g_coverSession=g_rematchView.session;g_coverWorker=g_rematchView.workerTickMs;
        g_coverDeadline=g_rematchView.coverDeadline;g_coverEnabled=captureHooks;
        if(!captureHooks || !rematchReady || !CoverCaptures(t)) {
            CloseCover("cancelled/stale/unavailable");
        } else {
            // Keep native simulation running; do not call PauseDetect/frame-advance.
            g_lastPresent=(LONG64)t;OwnPolling(t);return;
        }
    } else if(g_coverToken.load()) {
        MLOG("transition finished: %s",g_rematchView.coverReason);
        CloseCover(g_rematchView.coverReason);
    }

    g_lastPresent = (LONG64)t;
    OwnPolling(t);
    SampleRates(t);
    PauseDetect(t);  // also feeds the frame-generation status row (why FG is paused)
    OutfitsTick(t);  // Outfits tab: a picked outfit is put on here, on a safe frame
    ProcessRemote();  // vpad pipe: 'menu get / set' (1.7.37)
    ProcessShrineReload();  // Shrine launcher live settings reload (zero-I/O fast path)
    // The add-on opened its own menu (arena Return gate page): the host draws and drives it, so open the host menu on the Rematch page.
    // Without this the add-on's menu state was 'open' but nothing was drawn and no input reached it (user: Return / Fight again did nothing).
    if (rematchReady && !g_disabled && !g_open && !g_rematchPage && !g_rematchClosePending && !g_rematchAwait && !g_coverToken.load() &&
        (g_rematchView.flags & rmb::Open) && t >= g_rematchNoAutoOpenUntil) {
        Open("Boss Rematch request");
        g_rematchPage = true; g_rematchOpened = true; g_rematchFromAddon = true;
        for (auto& repeat : g_rep) repeat = 0;
    }
    if (InterlockedExchange(&g_extCloseReq, 0) && g_open) Close("add-on request: a native box is open, the player answers it");  // #13796 safety net
    if (InterlockedExchange(&g_toggleReq, 0) && t - (ULONGLONG)g_toggleAt < 1000) {
        const LONG src = g_toggleSrc;
        if (g_open) Close(SrcName(src));
        else Open(SrcName(src));  // test8: where the player left it, not the Training / Boss Matches page (#13529 dropped)
    }
    OverlayKeyTick(t);  // [Menu] OverlayKey: show / hide the top-right reminder
    PromptTick(t);      // first-launch popup: shown only at a safe moment, hidden the moment that ends (also while the menu is open)
    if (!g_open) {
        NoteSelection();
        InterlockedExchange(&g_pressed, 0);
        InterlockedExchange(&g_padPressed, 0);
        InterlockedExchange(&g_mouseCursorInPanel, 0);
        InterlockedExchange(&g_mouseWheel, 0);
        g_mouseVisible = false;
        g_mouseLeftDown = false;
        g_mouseRightDown = false;
        g_mouseHostSteps = 0;
        g_mouseHostPendingAct = 0;
        g_rep[0] = g_rep[1] = g_rep[2] = g_rep[3] = 0;
        return;
    }
    const uint32_t pressed = (uint32_t)InterlockedExchange(&g_pressed, 0);
    const uint32_t padPressed = (uint32_t)InterlockedExchange(&g_padPressed, 0) & pressed;
    if (padPressed) g_mouseVisible = false;
    if (pressed) { g_mouseHostSteps = 0; g_mouseHostPendingAct = 0; }
    g_okFromPad = (padPressed & N_OK) != 0;
    if (rbox::g_on) {  // #64882 Report box: owns every edge while open (nothing typed goes to the input ring)
        uint32_t heldNow = 0;
        for (int i = 0; i < 4; ++i)
            if (t - (ULONGLONG)g_padHeldAt[i] < 300) heldNow |= PadNav((uint32_t)g_padHeld[i]);
        if (!g_rbKeyMsg && t - (ULONGLONG)g_keyHeldAt < 300) heldNow |= KeyNav((uint32_t)g_keyHeld);
        rbox::Handle(pressed, padPressed, heldNow, t);
        g_rbOn = rbox::g_on;
        return;
    }
    if (pressed) {  // menu navigation edges for the report input ring (design notes/auto-report.md "Input ring")
        static const struct { uint32_t bit; const char* name; } kNames[] = {{N_UP, "up"}, {N_DOWN, "down"}, {N_LEFT, "left"}, {N_RIGHT, "right"},
            {N_OK, "ok"}, {N_BACK, "back"}, {N_PAGEUP, "pgup"}, {N_PAGEDOWN, "pgdn"}, {N_CLOSE, "close"}, {N_HOME, "home"},
            {N_TAB_PREV, "tab_prev"}, {N_TAB_NEXT, "tab_next"}, {N_SUB_PREV, "sub_prev"}, {N_SUB_NEXT, "sub_next"}, {N_X, "x"}};
        for (const auto& k : kNames)
            if (pressed & k.bit) reportsend::NoteInput((padPressed & k.bit) ? "pad" : "key", k.name);
    }
    if (TryPadHome(pressed)) return;
    if (TryPadClose(pressed,t)) return;
    if (g_rematchPage && g_hostPendingAct) return;  // waiting for that provider's first snapshot (draw shows "Waiting")
    if (g_rematchPage) {
        if (!rematchReady) {
            Close("rematch worker stale/unavailable");
            return; // fail closed; ordinary neutral-release latches still apply
        }
        // #13796: a mode page opened by the shortcut (OpenModePage, g_rematchOpened false) that B closed at its base also leaves at once
        // (B = back one page = the host's first page), instead of waiting for a second B on a page that no longer draws anything.
        if ((g_rematchOpened || g_rematchLastAction == rmb::Back) && !(g_rematchView.flags & rmb::Open) && !g_rematchAwait) {
            // user #13796: a page the add-on opened by itself (the physical Return object) is the whole menu: B closes it, it never
            // falls back to the mod menu's first page (that second screen is where the player got stuck).
            const bool toHost = (g_rematchView.flags & rmb::HostMenu) != 0;  // #38077: hosted 'Mod menu' row
            const bool back = g_rematchLastAction == rmb::Back || toHost, fromAddon = g_rematchFromAddon && !toHost;
            // pages_abi.h cross-tab jump: the provider closed its page asking for another provider's tab (Training > Boss Matches)
            const char* gotoSvc = nullptr;
            if (g_activeHost >= 0 && (g_provGotoFlags & pageroute::kFlagGoto) && g_prov[g_activeHost].p && N3PAGES_HAS(g_prov[g_activeHost].p, goto_tab) &&
                g_prov[g_activeHost].p->goto_tab)
                gotoSvc = g_prov[g_activeHost].p->goto_tab(g_rematchSession.load());
            // the Boss Matches page drawn through the bridge (BR's own auto-open, e.g. the Return gate): page.BossRematch shares that
            // session and answers its jump (the Return gate's Training rows)
            if (!gotoSvc && g_activeHost < 0 && (g_rematchView.flags & rmb::CloseRequested))
                if (const N3PageProvider* rp = ProviderTable(pageroute::kSlotRematch))
                    if (N3PAGES_HAS(rp, goto_tab) && rp->goto_tab) gotoSvc = rp->goto_tab(g_rematchSession.load());
            const int gotoTab = HostedRowOfSlot(pageroute::SlotOfSvc(gotoSvc));
            const bool modTabPage = g_hostTab >= kModTabFirst && g_hostTab < kModTabFirst + kModTabMax;
            const bool closeReq = (g_rematchView.flags & rmb::CloseRequested) != 0;
            CloseRematchHostPage();
            if (modTabPage && !closeReq) {  // B on the mod's own page: back to its tab (pModPage)
                for (auto& repeat : g_rep) repeat = 0;
                return;
            }
            if (gotoSvc) {
                const bool ok = gotoTab >= 0 && HostedModLoaded(gotoTab) && OpenTabDest(gotoTab, "page provider jump");
                MLOG("page provider jump to %s: %s", gotoSvc, ok ? "opened" : "target absent, ignored");
                if (ok) return;
            }
            if (toHost) EnterFirstTab();
            else if (!back) CloseRematchAction();
            else if (fromAddon || !g_cfg.layout) Close(fromAddon ? "B on the Return object page" : "B / Esc");
            return;
        }
        if (g_rematchAwait || !(g_rematchView.flags & rmb::Open)) {
            if (pressed & N_BACK) { const bool fromAddon = g_rematchFromAddon; CloseRematchHostPage(); if (fromAddon || !g_cfg.layout) Close("B / Esc"); }
            return;
        }
        // One normalized edge per frame; Back wins, then paging/navigation.
        // The addon worker rechecks the displayed generation before dispatch.
        // #44232: bumpers switch tabs, except inside a value editor and on the Return object's own page (that page is the whole menu).
        const uint32_t acts = NavRepeat(pressed, t);  // held pad/key repeats here too (400 ms, then 90 ms)
        const uint32_t tab = pressed & (N_TAB_PREV | N_TAB_NEXT);
        const uint32_t sub = pressed & (N_SUB_PREV | N_SUB_NEXT);
        if (pressed & N_BACK) PostRematchAction(rmb::Back);
        else if (tab) { if (tab != (N_TAB_PREV | N_TAB_NEXT) && !g_rematchFromAddon && !(g_rematchView.flags & rmb::Editing)) SwitchTab(tab == N_TAB_NEXT ? 1 : -1); }
        else if (sub) { if (sub != (N_SUB_PREV | N_SUB_NEXT) && !g_rematchFromAddon && !(g_rematchView.flags & rmb::Editing)) SwitchSubTab(sub == N_SUB_NEXT ? 1 : -1); }
        else if (pressed & N_PAGEUP) PostRematchNav(rmb::PageUp);
        else if (pressed & N_PAGEDOWN) PostRematchNav(rmb::PageDown);
        else if (acts & N_UP) PostRematchNav(rmb::Up);
        else if (acts & N_DOWN) PostRematchNav(rmb::Down);
        else if (acts & N_LEFT) PostRematchNav(rmb::Left);
        else if (acts & N_RIGHT) PostRematchNav(rmb::Right);
        else if (pressed & N_OK) { CaptureRematchAction(); PostRematchNav(rmb::Accept); }
        else if (DrainMouseHostSteps()) return;
        else {
            PollMouse(t, true);
            RetryRematchNav();
        }
        return;
    }
    // Back owns a mixed input frame: cancelling a confirmation/page must never
    // activate the row being left, even if A arrives in the same Present.
    if (pressed & N_BACK) {
        Back();
        return;
    }
    if (const uint32_t tab = pressed & (N_TAB_PREV | N_TAB_NEXT)) {  // #44232: one bumper = one pack tab; both at once = nothing
        if (tab != (N_TAB_PREV | N_TAB_NEXT)) SwitchTab(tab == N_TAB_NEXT ? 1 : -1);
        return;
    }
    if (const uint32_t sub = pressed & (N_SUB_PREV | N_SUB_NEXT)) {  // LT / RT (or [ / ]): sub-tab within the active pack
        if (sub != (N_SUB_PREV | N_SUB_NEXT)) SwitchSubTab(sub == N_SUB_NEXT ? 1 : -1);
        return;
    }
    if (pressed & (N_PAGEUP | N_PAGEDOWN)) {
        if ((pressed & (N_PAGEUP | N_PAGEDOWN)) == N_PAGEUP) MovePage(-1);
        else if ((pressed & (N_PAGEUP | N_PAGEDOWN)) == N_PAGEDOWN) MovePage(1);
        return;
    }
    const uint32_t acts = NavRepeat(pressed, t);
    for (int d = 0; d < 4; ++d) {
        if (!(acts & kNavDirs[d])) continue;
        if (d == 0) Move(-1);
        else if (d == 1) Move(+1);
        else ChangeLogged(g_sel, d == 2 ? -1 : +1);
    }
    if (pressed & N_OK) ChangeLogged(g_sel, 0);
    PollMouse(t, pressed == 0 && acts == 0);
    NoteSelection();
}

// human #121835: 'MENU: closed (rematch action)' named no page and no row, so a real Boss Match
// could not be told from the Training row the player pressed. Captured on Accept, while the
// hosted snapshot still shows the page title and the selected row.
// After OnPresentImpl on purpose: nav_repeat_axis_offline and menu_pad_input_offline compile
// the slice from NavRepeat up to 'void OnPresentImpl()', and this block needs strlen, HMODULE,
// g_rematchView and std::min.
static char g_actPage[96];
static char g_actRow[112];

static void CopyMenuLabel(char* dst, size_t n, const char* s) {
    if (!dst || n < 2) return;
    size_t i = 0;
    if (!s) s = "";
    while (*s == ' ' || *s == '>') ++s;
    for (; *s && i + 1 < n; ++s) {
        unsigned char c = (unsigned char)*s;
        if (c < 32 || c == '"' || c == '%') c = ' ';
        dst[i++] = (char)c;
    }
    dst[i] = 0;
    for (char* p = dst; *p; ++p) {
        if (*p == '\t' || (p[0] == ' ' && p[1] == ' ' && p[2] == ' ')) { *p = 0; break; }
    }
    size_t k = strlen(dst);
    while (k && dst[k - 1] == ' ') dst[--k] = 0;
}

// 2.0.28 layers audit: kept here for the menustate service's take_action (tool_services.h); Training takes it on Fight now.
// No call into Training (was Nioh3Training_SetMenuAction).
menu_action::Slot g_menuAction;
static void PublishMenuAction() { g_menuAction.Put(g_actPage, g_actRow[0] ? g_actRow : "(no row)", GetTickCount64()); }
int TakeMenuAction(char* page, int pageCap, char* row, int rowCap) { return g_menuAction.Take(page, pageCap, row, rowCap, GetTickCount64()); }

static void CaptureRematchAction() {
    g_actPage[0] = 0;
    g_actRow[0] = 0;
    if (g_rematchView.rowCount && !g_rematchView.rows[0].selected) {
        const char* t = g_rematchView.rows[0].text;
        const char* ver = strstr(t, " (");
        if (ver && ver > t) {
            char tmp[112];
            snprintf(tmp, sizeof tmp, "%.*s", (int)std::min((size_t)(ver - t), sizeof tmp - 1), t);
            CopyMenuLabel(g_actPage, sizeof g_actPage, tmp);
        } else {
            CopyMenuLabel(g_actPage, sizeof g_actPage, t);
        }
    }
    if (!g_actPage[0]) {
        const char* tab = TabName(g_hostTab);
        CopyMenuLabel(g_actPage, sizeof g_actPage, tab && tab[0] ? tab : "Boss Matches");
    }
    for (uint32_t i = 0; i < HostRowCount(); ++i) {
        if (!HostRow(i).selected) continue;
        CopyMenuLabel(g_actRow, sizeof g_actRow, HostRow(i).text);
        break;
    }
    if (!g_actRow[0]) snprintf(g_actRow, sizeof g_actRow, "(no row)");
    PublishMenuAction();
}

static void CloseRematchAction() {
    if (!g_actPage[0]) CaptureRematchAction();
    char how[240];
    snprintf(how, sizeof how, "rematch action page \"%s\" row \"%s\"", g_actPage, g_actRow[0] ? g_actRow : "(no row)");
    g_actPage[0] = 0;
    g_actRow[0] = 0;
    Close(how);
}

static bool DrainMouseHostSteps() {
    if (!g_rematchPage || g_rematchAwait || !(g_rematchView.flags & rmb::Open)) return false;
    if (g_mouseHostSteps > 0) {
        --g_mouseHostSteps;
        PostRematchNav(rmb::Down);
        return true;
    }
    if (g_mouseHostSteps < 0) {
        ++g_mouseHostSteps;
        PostRematchNav(rmb::Up);
        return true;
    }
    if (g_mouseHostPendingAct) {
        const int act = g_mouseHostPendingAct;
        g_mouseHostPendingAct = 0;
        if (act == 2) PostRematchNav(rmb::Left);
        else if (act == 3) PostRematchNav(rmb::Right);
        else { CaptureRematchAction(); PostRematchNav(rmb::Accept); }
        return true;
    }
    return false;
}

static bool HandleMouse(float mx, float my, bool lClick, bool rClick, int wheelSteps, bool moved, ULONGLONG t, bool allowActions) {
    g_mouseX = mx;
    g_mouseY = my;
    const bool inPanel = g_panelW > 0.f && g_panelH > 0.f &&
                         mx >= g_panelX && mx < g_panelX + g_panelW &&
                         my >= g_panelY && my < g_panelY + g_panelH;
    InterlockedExchange(&g_mouseCursorInPanel, inPanel ? 1 : 0);
    if (moved || lClick || rClick || wheelSteps != 0) {
        g_mouseVisible = true;
        g_mouseActiveAt = t;
    } else if (g_mouseVisible && t - g_mouseActiveAt > 4000) {
        g_mouseVisible = false;
    }
    const int hit = inPanel ? FindHit(mx, my) : -1;
    g_mouseHoverHit = hit;
    if (!allowActions || (!lClick && !rClick && wheelSteps == 0)) return false;
    g_mouseHostSteps = 0;
    g_mouseHostPendingAct = 0;
    if (!inPanel) return false;
    if (InputTrusted(1, 0, true)) ModalityToKey(0, true);
    if (wheelSteps != 0) {
        if (g_rematchPage) {
            if (!g_rematchAwait && (g_rematchView.flags & rmb::Open)) {
                PostRematchNav(wheelSteps > 0 ? rmb::Up : rmb::Down);
                if (wheelSteps > 1) g_mouseHostSteps = -(std::min(wheelSteps - 1, 4));
                else if (wheelSteps < -1) g_mouseHostSteps = std::min(-wheelSteps - 1, 4);
            }
        } else {
            const int dir = wheelSteps > 0 ? -1 : 1;
            const int steps = std::min(std::abs(wheelSteps), 5);
            for (int s = 0; s < steps; ++s) Move(dir);
            NoteSelection();
        }
        return true;
    }
    if (rClick) {
        if (hit >= 0) {
            const HitRect& r = g_hits[hit];
            if (r.kind == kHitFlatRow && r.stepper) {
                g_sel = r.id;
                ChangeLogged(r.id, -1);
                NoteSelection();
                return true;
            }
            if (r.kind == kHitHostRow && r.stepper && g_rematchPage && !g_rematchAwait && (g_rematchView.flags & rmb::Open)) {
                if (r.id == g_mouseHostCurSelIdx) PostRematchNav(rmb::Left);
                else {
                    g_mouseHostSteps = r.id - g_mouseHostCurSelIdx;
                    g_mouseHostPendingAct = 2;
                    DrainMouseHostSteps();
                }
                return true;
            }
        }
        if (g_rematchPage) PostRematchAction(rmb::Back);
        else Back();
        return true;
    }
    if (!lClick || hit < 0) return false;
    const HitRect& r = g_hits[hit];
    const bool canSwitchTab = !g_rematchPage || (!g_rematchFromAddon && !(g_rematchView.flags & rmb::Editing));
    switch (r.kind) {
        case kHitPackPrev: if (canSwitchTab) SwitchTab(-1); return true;
        case kHitPackNext: if (canSwitchTab) SwitchTab(1); return true;
        case kHitPack: if (canSwitchTab) SwitchToPack(r.id); return true;
        case kHitSubPrev: if (canSwitchTab) SwitchSubTab(-1); return true;
        case kHitSubNext: if (canSwitchTab) SwitchSubTab(1); return true;
        case kHitSub: if (canSwitchTab) SwitchToSub(r.id); return true;
        case kHitFlatRow: {
            const bool wasSel = (g_sel == r.id);
            g_sel = r.id;
            if (r.stepper) {
                if (mx >= r.valX) ChangeLogged(r.id, mx < r.valMidX ? -1 : +1);
                else if (wasSel) ChangeLogged(r.id, 0);
            } else {
                ChangeLogged(r.id, 0);
            }
            NoteSelection();
            return true;
        }
        case kHitHostRow: {
            if (!g_rematchPage || g_rematchAwait || !(g_rematchView.flags & rmb::Open)) return false;
            const int act = r.stepper ? (mx >= r.valX ? (mx < r.valMidX ? 2 : 3) : (r.id == g_mouseHostCurSelIdx ? 1 : 0)) : 1;
            if (r.id == g_mouseHostCurSelIdx) {
                if (act == 2) PostRematchNav(rmb::Left);
                else if (act == 3) PostRematchNav(rmb::Right);
                else if (act == 1) { CaptureRematchAction(); PostRematchNav(rmb::Accept); }
            } else {
                g_mouseHostSteps = r.id - g_mouseHostCurSelIdx;
                g_mouseHostPendingAct = act;
                DrainMouseHostSteps();
            }
            return true;
        }
        default: return false;
    }
}

static void PollMouse(ULONGLONG t, bool allowActions) {
    const int wheel = (int)InterlockedExchange(&g_mouseWheel, 0);
    if (!g_panelRenderW || !g_panelRenderH) return;
    HWND win = GetForegroundWindow();
    DWORD pid = 0;
    if (!win || !GetWindowThreadProcessId(win, &pid) || pid != GetCurrentProcessId()) {
        InterlockedExchange(&g_mouseCursorInPanel, 0);
        g_mouseLeftDown = false;
        g_mouseRightDown = false;
        return;
    }
    POINT pt{};
    RECT rc{};
    if (!GetCursorPos(&pt) || !ScreenToClient(win, &pt) || !GetClientRect(win, &rc) || rc.right <= 0 || rc.bottom <= 0) return;
    const float mx = (float)pt.x * (float)g_panelRenderW / (float)rc.right;
    const float my = (float)pt.y * (float)g_panelRenderH / (float)rc.bottom;
    const bool moved = g_lastMouseX >= 0.f && (std::fabs(mx - g_lastMouseX) > 1.5f || std::fabs(my - g_lastMouseY) > 1.5f);
    g_lastMouseX = mx;
    g_lastMouseY = my;
    const bool lDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    const bool rDown = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
    const bool lClick = lDown && !g_mouseLeftDown;
    const bool rClick = rDown && !g_mouseRightDown;
    g_mouseLeftDown = lDown;
    g_mouseRightDown = rDown;
    HandleMouse(mx, my, lClick, rClick, wheel, moved, t, allowActions);
}
