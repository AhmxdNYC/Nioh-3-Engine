// ---- per-present processing -----------------------------------------------------------------------------------------------
ULONGLONG g_lastOwnPad = 0, g_lastOwnPadScan = 0, g_lastOwnKey = 0;
bool g_ownConnected[4] = {};
padsearch::Search g_ownSearch;  // new controllers: not on this thread, the picture waits for it
bool g_loggedPadFallback = false, g_loggedKeyFallback = false;

bool g_paused = false;  // the reminder's "game is paused" (PauseDetect)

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
        g_ownSearch.Start(reinterpret_cast<padsearch::Read>(g_xiOwn));
        // empty slots are expensive on Windows: without the search thread probe them every 2 s
        const bool scan = g_ownSearch.state() == padsearch::kNo && t - g_lastOwnPadScan >= 2000;
        if (scan) g_lastOwnPadScan = t;
        for (DWORD i = 0; i < 4; ++i) {
            if (!g_ownConnected[i] && !scan && !g_ownSearch.Found(i)) continue;
            XINPUT_STATE st{};
            g_ownConnected[i] = g_xiOwn(i, &st) == ERROR_SUCCESS;
            g_ownSearch.Use(i, g_ownConnected[i]);
            if (!g_ownConnected[i]) g_ownSearch.Lost(i);
            if (g_ownConnected[i]) PadFeedSafe(i, &st, true);
        }
    }
    // keyboard: only when the DirectInput hook has not seen a keyboard read recently (100 ms while open, matching controller)
    if (t - (ULONGLONG)g_lastKeyFeed > (g_open ? 100u : 500u) && t - g_lastOwnKey >= 16) {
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

// ---- which game screen is up: the GameState tool's sample, turned into the menu's gates (common/game_gate_calc.h) ----
bool g_menuShown = false;
volatile LONG g_ctlOff = 0;    // vpad state / tests: 1 = the game took control from the player (debounced)
gamegate::LoadTail g_loadTail;
gamegate::MenuBlockSeen g_blkSeen;  // #168467: the open menu has put an entry in the input-block list

// #183: the report snapshot shows which game signal holds the gate (the tool's own change lines are capped per session)
static void PauseGateSnapshot(const gamegate::Gates& g, uint32_t ctlMask) {
    static int last = -1;
    static uint32_t lastMask = 0xFFFFFFFFu;
    const int gate = (g.menuShown ? 1 : 0) | (g.stopPaused ? 2 : 0) | (g.controlOff ? 4 : 0) | (g.stick ? 8 : 0);
    if (gate == last && ctlMask == lastMask) return;
    last = gate;
    lastMask = ctlMask;
    reports::SetStateF("game menu gate", "%s (menu signal %d, time stop %d, control-off %d mask %X, stick held %d)", g.open ? "ON" : "off",
                           g.menuShown ? 1 : 0, g.stopPaused ? 1 : 0, g.controlOff ? 1 : 0, ctlMask, g.stick ? 1 : 0);
}
// Present thread, once per picture. No tool, or no current sample: every gate is closed, so the pad and the overlays stay as they are.
void PauseDetect() {
    const N3GameStateApi* tool = N3GameStateGet("Menu");
    N3GameState s = {};
    s.size = sizeof s;
    const bool have = tool && tool->get(&s) != 0;
    const gamegate::Gates g = gamegate::From(s, have, tool ? tool->stop_flags() : -1, g_cfg.pauseSrc, g_blkSeen);
    if (!g_n3gm.told) {
        const char* why = nullptr;
        N3GameMenu("Menu", N3GS_GATE_PAD | N3GS_STICK_SCREEN, &why);
        if (why) MLOG("game menus are not seen: %s. Hold-to-repeat, the pause reminder and hiding overlays in game menus are off", why);
    }
    g_menuShown = g.menuShown;
    g_stopPaused = g.stopPaused;
    g_paused = g.paused;
    g_pauseReason = g.reason;
    g_ctlOff = g.controlOff ? 1 : 0;
    g_gameMenuOpen = g.open ? 1 : 0;
    g_gameMenuLive = g.live ? 1 : 0;
    g_gsTool = tool;
    g_loadPad = g_loadTail.Update(s, have);
    g_ovMenuGate = g.overlay ? 1 : 0;
    g_gameMenuStick = g.stick ? 1 : 0;
    PauseGateSnapshot(g, s.control_mask);
}

// The mod whose page the menu shows: a hosted page, or the tab made from its manifest. "" = none.
const char* OpenPageMod() {
    if (!g_open) return "";
    const int id = g_rematchPage ? g_hostTab : g_pages.page == pModPage ? kModTabFirst + g_modTab : -1, slot = HostedSlot(id), tab = id - kModTabFirst;
    if (slot >= 0) return pageroute::g_pageSlot[slot].mod.c_str();
    return tab >= 0 && tab < (int)modtabs::g_tabs.size() ? modtabs::g_tabs[(size_t)tab].m.name.c_str() : "";
}
// Once per picture, for overlay_rule.h: whose overlays stay on screen while the menu is open.
void OverlayPageFrame() {
    static std::string was;
    const char* mod = OpenPageMod();
    if (was != mod || (*mod && !ovrule::g_pageModule.load())) { was = mod; ovrule::g_pageModule = *mod ? modtabs::ImageOf(mod) : nullptr; }
    const int pg = g_pages.page;
    ovrule::g_menuPage = g_open && !g_rematchPage && (pg == pOvFps || pg == pOvController || pg == pOvInput);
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
    else if (id == kReportRow) snprintf(out, (size_t)cap, "Report");
    else if (const int f = modehome::FoldIndex(id); f >= 0) snprintf(out, (size_t)cap, "%s: open or fold", modehome::FoldName(f).c_str());
    else if (modehome::IndexIn(id, kModeFirst) >= 0) snprintf(out, (size_t)cap, "Open %s", modehome::At(id - kModeFirst).name.c_str());
    else if (modehome::IndexIn(id, kModeSwitchFirst) >= 0) snprintf(out, (size_t)cap, "%s on / off", modehome::At(id - kModeSwitchFirst).name.c_str());
    else if (modtabs::PageOfRow(id)) snprintf(out, (size_t)cap, "%s", TabName(id));
    else if (id >= kHotkeyRowFirst && id < kHotkeyRowFirst + kHotkeyRowMax) {
        const int idx = id - kHotkeyRowFirst;
        snprintf(out, (size_t)cap, "%s", idx < hotkeys::Count() ? hotkeys::g_entries[idx].action.c_str() : "hotkey");
    }
    else if (ResetRowOf(id) >= 0) snprintf(out, (size_t)cap, "%s", resetcalc::Text(ResetRowOf(id), N3RESET_LABEL));
    else if (id == kShareDataRow) snprintf(out, (size_t)cap, "Share data");
    else if ((id >= kModTabFirst && id < kModTabFirst + kModTabMax)) snprintf(out, (size_t)cap, "%s", TabName(id));
    else if (id >= kModsOnFirst && id < kModsOnFirst + kModsOnMax)
        snprintf(out, (size_t)cap, "%s", id - kModsOnFirst < (int)modtabs::g_names.size() ? modtabs::Disp(id - kModsOnFirst) : "mod");
    else if (IsCardRow(id)) snprintf(out, (size_t)cap, "%s", id - kModsCardFirst < (int)modtabs::g_mods.size() ? modtabs::g_mods[id - kModsCardFirst].card.c_str() : "card");
    else if (id >= kModItemFirst && id < kModItemFirst + kModItemMax) {
        const int r = id - kModItemFirst;
        const bool ok = g_modTab >= 0 && g_modTab < (int)modtabs::g_tabs.size() && r < (int)modtabs::g_tabs[g_modTab].m.rows.size();
        snprintf(out, (size_t)cap, "%s", ok ? modtabs::g_tabs[g_modTab].m.rows[r].label.c_str() : "row");
    }
    else if (id == kModPageRow) { const N3PageProvider* p = ModTabProvider(g_modTab); snprintf(out, (size_t)cap, "%s", p && p->title ? p->title : "page"); }
    else if (id >= kPatchRelFirst && id < kPatchRelFirst + PatchReleaseCount()) snprintf(out, (size_t)cap, "%s", PatchReleases()[id - kPatchRelFirst].tag);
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
    const int nowHost = g_rematchPage ? g_hostTab : 0;
    if (nowHost != host) {
        host = nowHost;
        if (nowHost) inputlog::NoteMenu("page", TabName(g_hostTab), "", "", "");
    }
    if (!g_open) { prev = -99999; return; }
    if (g_sel == prev) return;
    prev = g_sel;
    char lab[64];
    RowLabel(g_sel, lab, (int)sizeof lab);
    inputlog::NoteMenu("row", PageName(g_pages.page), lab, "", "");
}

// Up/Down/Left/Right: the edge, then (held pad / key) the first repeat after 400 ms and every 90 ms. Shared by the mod menu and the
// hosted pages. Returns the directions to act on now.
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

namespace modkeys { void Tick(ULONGLONG t); }  // menu/modkeys.h
void PromptTick(ULONGLONG t);      // menu/overlayprompt.h
void OverlayKeyTick(ULONGLONG t);

// menustate open_page: a mod's page asked for from the game (Training's Return object). The page is the whole menu, like Boss Rematch's own.
std::atomic<int> g_askPage{-1};
std::atomic<ULONGLONG> g_askPageAt{0};
// A page a button press in the game opened: a quick second press must not choose its first row (that could be the way home). In ms from its opening
constexpr ULONGLONG kAskQuietMs = 400;
ULONGLONG g_askQuiet = 0;  // present thread
int OpenPage(const char* svc) {
    const int row = HostedRowOfSlot(pageroute::SlotOfSvc(svc));
    if (row < 0 || !Enabled() || g_disabled || g_open || !HostedModLoaded(row)) return 0;
    g_askPageAt = Now();
    g_askPage = row;
    return 1;
}
void AskedPageTick(ULONGLONG t) {
    const int row = g_askPage.load();
    if (row < 0) return;
    if (t - g_askPageAt.load() > 1500 || g_open || g_disabled) { g_askPage = -1; return; }  // opened by hand meanwhile, or no frame for too long
    if (g_rematchClosePending || g_rematchAwait || g_coverToken.load()) return;
    g_askPage = -1;
    Open("a mod's page");
    if (OpenTabDest(row, "asked page")) { g_rematchFromAddon = true; g_askQuiet = t + kAskQuietMs; }
    else Close("asked page unavailable");
}

constexpr uint32_t kActBits = N_OK | N_LEFT | N_RIGHT;  // presses that change the selected row
bool RowReady(ULONGLONG t) { return look::RowSeen() && t >= g_askQuiet; }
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
    const ULONGLONG t = Now();
    // No hosted page on screen: the page with Home=1 is the home host (it may open its own page from the Return object). It is
    // attached here, so only after an actual usable Present.
    if (!g_rematchPage && !g_rematchAwait) ActivateHome();
    const bool rematchReady = RefreshRematchHost(t);
    if (HiddenPageWantsClose(g_open != 0, t) && g_open) Close("a page that is not on screen asked for it");
    if (const int hs = HostedSlot(g_hostTab); g_rematchPage && hs >= 0 && !pageroute::g_pageSlot[hs].when.empty() && !HostedModLoaded(g_hostTab) && !(g_rematchView.flags & rmb::CloseRequested)) {
        CloseRematchHostPage();  // its time is over (When=): its tab is gone
        EnterFirstTab();
    }
    if (g_rematchPage && g_hostPendingAct) {  // a provider attached a moment ago: post its open once it has a snapshot
        if (rematchReady && PostRematchAction(g_hostPendingAct)) g_hostPendingAct = 0;
        else if (t >= g_hostPendingUntil) { MLOG("page provider %s: %s for 1.5 s, tab closed", HostSvcName(g_hostWanted >= 0 ? g_hostWanted : g_activeHost), g_hostWanted >= 0 ? "busy" : "no first snapshot"); g_hostPendingAct = 0; CloseRematchHostPage(); }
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
            const bool own=g_coverCancel.load(), started=g_rematchView.coverPhase>=3;
            CloseCover(own?"closed by the player":"cover unavailable",
                own?(started?"Loading screen hidden. The boss fight goes on.":"Loading screen hidden."):
                started?"The loading screen closed early. The boss fight goes on.":"The loading screen could not be shown.");
        } else {
            // Keep native simulation running; do not call PauseDetect/frame-advance.
            g_lastPresent=(LONG64)t;OwnPolling(t);return;
        }
    } else if(g_coverToken.load()) {
        MLOG("transition finished: %s",g_rematchView.coverReason);
        CloseCover("finished",g_rematchView.coverReason);
    }

    g_lastPresent = (LONG64)t;
    OwnPolling(t);
    PauseDetect();  // also feeds the frame-generation status row (why FG is paused)
    ProcessRemote();  // menustate / LiveCtl: 'menu get / set' (1.7.37)
    ProcessShrineReload();  // Shrine launcher live settings reload (zero-I/O fast path)
    // The add-on opened its own menu (arena Return gate page): the host draws and drives it, so open the host menu on the Rematch page.
    // Without this the add-on's menu state was 'open' but nothing was drawn and no input reached it (Return / Fight again did nothing).
    if (rematchReady && !g_disabled && !g_open && !g_rematchPage && !g_rematchClosePending && !g_rematchAwait && !g_coverToken.load() &&
        (g_rematchView.flags & rmb::Open) && t >= g_rematchNoAutoOpenUntil) {
        Open("Boss Rematch request");
        g_rematchPage = true; g_rematchOpened = true; g_rematchFromAddon = true;
        for (auto& repeat : g_rep) repeat = 0;
    }
    AskedPageTick(t);
    if (InterlockedExchange(&g_extCloseReq, 0) && g_open) Close("add-on request: a native box is open, the player answers it");  // #13796 safety net
    if (InterlockedExchange(&g_toggleReq, 0) && t - (ULONGLONG)g_toggleAt < 1000) {
        const LONG src = g_toggleSrc;
        if (g_open) Close(SrcName(src));
        else Open(SrcName(src));  // test8: where the player left it, not the Training / One boss page (#13529 dropped)
    }
    OverlayKeyTick(t);  // [Menu] OverlayKey: show / hide the top-right reminder
    modkeys::Tick(t);   // the on / off keys of the mods, and the shortcuts of mods that are off
    PromptTick(t);      // first-launch popup: shown only at a safe moment, hidden the moment that ends (also while the menu is open)
    OverlayPageFrame();
    secs::Frame(g_open != 0);  // sections that save late are asked to save when the menu closes
    if (!g_open) {
        InterlockedExchange(&look::g_onModsPage, 0);
        InterlockedExchange(&g_extraKeyAct, 0);
        look::SearchFocus(false);
        InterlockedExchange64(&g_searchExitUntil, 0);
        NoteSelection();
        InterlockedExchange(&g_pressed, 0);
        InterlockedExchange(&g_padPressed, 0);
        InterlockedExchange(&g_mouseCursorInPanel, 0);
        InterlockedExchange(&g_mouseWheel, 0);
        g_mouseVisible = false;
        g_mouseLeftDown = false;
        g_mouseRightDown = false;
        g_mouseHostSteps = 0;
        hostclick::Stop();
        g_rep[0] = g_rep[1] = g_rep[2] = g_rep[3] = 0;
        return;
    }
    uint32_t pressed = (uint32_t)InterlockedExchange(&g_pressed, 0);
    const uint32_t padPressed = (uint32_t)InterlockedExchange(&g_padPressed, 0) & pressed;
    const LONG extraAct = InterlockedExchange(&g_extraKeyAct, 0);
    InterlockedExchange(&look::g_onModsPage, (!g_rematchPage && g_pages.page == pModsList && look::Active()) ? 1 : 0);
    if (padPressed) g_mouseVisible = false;
    if (pressed) { g_mouseHostSteps = 0; hostclick::Stop(); }
    g_okFromPad = (padPressed & N_OK) != 0;
    if (rbox::g_on) {  // #64882 Report box: owns every edge while open (nothing typed goes to the input ring)
        uint32_t heldNow = 0;
        for (int i = 0; i < 4; ++i)
            if (t - (ULONGLONG)g_padHeldAt[i] < 300) heldNow |= PadNav((uint32_t)g_padHeld[i]);
        if (!g_rbKeyMsg && t - (ULONGLONG)g_keyHeldAt < 300) heldNow |= KeyNav((uint32_t)g_keyHeld);
        const uint32_t can = look::RowSeen() ? ~0u : ~kActBits;
        rbox::Handle(pressed & can, padPressed & can, heldNow & can, t);
        if (rbox::g_on && look::Showing()) PollMouse(t, true);
        g_rbOn = rbox::g_on;
        if (!rbox::g_on && !g_rematchPage && g_pages.page == pModsList) look::ClampSelection();
        return;
    }
    if (look::g_helpDialog) {
        if ((pressed & (N_BACK | N_OK | N_HELP | N_CLOSE)) || (extraAct & EK_HELP)) { look::g_helpDialog = false; return; }
        PollMouse(t, true);
        return;
    }
    if (look::Active() && (((pressed & N_HELP) && t - g_openedTick > 350) || (extraAct & EK_HELP))) {
        look::SearchFocus(false);
        InterlockedExchange64(&g_searchExitUntil, 0);
        look::g_helpDialog = true;
        return;
    }
    const bool searchExitQuiet = t < (ULONGLONG)InterlockedCompareExchange64(&g_searchExitUntil, 0, 0);
    if (g_searchFocus) {
        if (padPressed) {
            look::SearchFocus(false);
            pressed = padPressed;
        } else {
            look::ClampSelection();
            for (auto& repeat : g_rep) repeat = 0;
            PollMouse(t, true);
            return;
        }
    }
    if (extraAct & EK_SEARCH_EXIT) {
        look::ClampSelection();
        for (auto& repeat : g_rep) repeat = 0;
        return;
    }
    if (extraAct & EK_SEARCH) {
        look::ClampSelection();
        for (auto& repeat : g_rep) repeat = 0;
        return;
    }
    if (searchExitQuiet) {
        pressed &= ~(N_BACK | N_OK | N_DOWN) | padPressed;
    }
    if (pressed) {  // menu navigation edges for the report input ring (design notes/auto-report.md "Input ring")
        static const struct { uint32_t bit; const char* name; } kNames[] = {{N_UP, "up"}, {N_DOWN, "down"}, {N_LEFT, "left"}, {N_RIGHT, "right"},
            {N_OK, "ok"}, {N_BACK, "back"}, {N_PAGEUP, "pgup"}, {N_PAGEDOWN, "pgdn"}, {N_CLOSE, "close"}, {N_HOME, "home"},
            {N_TAB_PREV, "tab_prev"}, {N_TAB_NEXT, "tab_next"}, {N_SUB_PREV, "sub_prev"}, {N_SUB_NEXT, "sub_next"}, {N_X, "x"}, {N_HELP, "help"}};
        for (const auto& k : kNames)
            if (pressed & k.bit) reports::NoteInput((padPressed & k.bit) ? "pad" : "key", k.name);
    }
    if (TryPadHome(pressed)) return;
    if (!g_rematchPage && look::Active() && (((pressed & N_CLOSE) && look::CanResetSelected()) || (extraAct & EK_RESET))) {
        if (look::ResetSelected(t)) return;
    }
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
            // a page the add-on opened by itself (the physical Return object) is the whole menu: B closes it, it never
            // falls back to the mod menu's first page (that second screen is where the player got stuck).
            const bool back = g_rematchLastAction == rmb::Back, fromAddon = g_rematchFromAddon;
            // pages_abi.h cross-tab jump: the provider closed its page asking for another provider's tab (Boss Rush's first page > One boss)
            const char* gotoSvc = nullptr;
            if (g_activeHost >= 0 && (g_provGotoFlags & pageroute::kFlagGoto) && g_prov[g_activeHost].p && N3PAGES_HAS(g_prov[g_activeHost].p, goto_tab) &&
                g_prov[g_activeHost].p->goto_tab)
                gotoSvc = g_prov[g_activeHost].p->goto_tab(g_rematchSession.load());
            const int gotoTab = HostedRowOfSlot(pageroute::SlotOfSvc(gotoSvc));
            const bool modTabPage = g_hostTab >= kModTabFirst && g_hostTab < kModTabFirst + kModTabMax && !OwnPageIsTab(g_hostTab - kModTabFirst);
            const bool closeReq = (g_rematchView.flags & rmb::CloseRequested) != 0;
            const int from = TabOf(g_hostTab);
            const int part = g_hostTab;  // B at the first page of a part (In=): its tab's own page
            const int home = g_fromModeHome;  // B at the first page of a mode opened from a front page goes back there
            CloseRematchHostPage();
            if (modTabPage && !closeReq) {  // B on the mod's own page: back to its tab (pModPage)
                for (auto& repeat : g_rep) repeat = 0;
                return;
            }
            if (gotoSvc) {
                const bool ok = gotoTab >= 0 && HostedModLoaded(gotoTab) && OpenTabDest(gotoTab, "page provider jump");
                MLOG("page provider jump to %s: %s", gotoSvc, ok ? "opened" : "target absent, ignored");
                if (ok && TabOf(gotoTab) == from) g_fromModeHome = home;  // still the same tab
                if (ok) return;
            }
            if (!back) CloseRematchAction();
            else if (!fromAddon && BackToTab(part, home)) {}
            else if (!fromAddon && home >= 0 && BackToModes(home)) {}
            else if (fromAddon || !g_cfg.layout) Close(fromAddon ? "B on the Return object page" : "B / Esc");
            return;
        }
        if (g_rematchAwait || !(g_rematchView.flags & rmb::Open)) {
            if (pressed & N_BACK) { const bool fromAddon = g_rematchFromAddon; const int home = g_fromModeHome; const int part = g_hostTab; CloseRematchHostPage(); if (!fromAddon && (BackToTab(part, home) || (home >= 0 && BackToModes(home)))) return; if (fromAddon || !g_cfg.layout) Close("B / Esc"); }
            return;
        }
        // One normalized edge per frame; Back wins, then paging/navigation.
        // The addon worker rechecks the displayed generation before dispatch.
        // #44232: bumpers switch tabs, except inside a value editor and on the Return object's own page (that page is the whole menu).
        uint32_t acts = NavRepeat(pressed, t);  // held pad/key repeats here too (400 ms, then 90 ms)
        const bool unseen = ((pressed | acts) & kActBits) && !RowReady(t);  // no press on a row that is not on screen yet
        if (unseen) acts &= ~kActBits;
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
        else if ((pressed & N_OK) && !unseen) { CaptureRematchAction(); PostRematchNav(rmb::Accept); }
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
    if (const uint32_t sub = pressed & (N_SUB_PREV | N_SUB_NEXT)) {  // LT / RT (or [ / ]): sub-tab within the active pack, or search/filter on Mods
        if (sub != (N_SUB_PREV | N_SUB_NEXT)) {
            if (g_pages.page == pModsList && look::Active() && !HasSubTabs()) {
                if (sub == N_SUB_PREV) { rbox::OpenSearch(look::SearchText().c_str(), (padPressed & N_SUB_PREV) != 0); g_rbOn = 1; }
                else { look::SetFilter((look::g_filterMode + 1) % 3, t); look::ClampSelection(); }
            } else {
                SwitchSubTab(sub == N_SUB_NEXT ? 1 : -1);
            }
        }
        return;
    }
    if (pressed & (N_PAGEUP | N_PAGEDOWN)) {
        if ((pressed & (N_PAGEUP | N_PAGEDOWN)) == N_PAGEUP) MovePage(-1);
        else if ((pressed & (N_PAGEUP | N_PAGEDOWN)) == N_PAGEDOWN) MovePage(1);
        return;
    }
    uint32_t acts = NavRepeat(pressed, t);
    const bool unseen = ((pressed | acts) & kActBits) && !RowReady(t);  // no press on a row that is not on screen yet
    if (unseen) acts &= ~kActBits;
    for (int d = 0; d < 4; ++d) {
        if (!(acts & kNavDirs[d])) continue;
        if (d == 0) Move(-1);
        else if (d == 1) Move(+1);
        else ChangeLogged(g_sel, d == 2 ? -1 : +1);
    }
    if ((pressed & N_OK) && !unseen) ChangeLogged(g_sel, 0);
    if (((pressed & N_X) || (extraAct & EK_EXPAND)) && !unseen) {
        if (g_pages.page == pModsList && look::Active()) {
            if (g_sel >= kModsOnFirst && g_sel < kModsOnFirst + kModsOnMax) look::ToggleExpandMod(g_sel - kModsOnFirst);
            else if (look::g_expandedMod >= 0 && g_sel != kModsAllRow && g_sel != kBackRow) {
                const int parent = kModsOnFirst + look::g_expandedMod;
                look::CollapseMod();
                g_sel = parent;
            } else if (look::IsGroupRow(g_sel)) look::ToggleGroup(g_sel - kModsGroupFirst, 0);
        } else if (g_pages.page == pModeHome) {
            if (modehome::FoldIndex(g_sel) >= 0) ChangeLogged(g_sel, 0);
            else if (const int m = modehome::IndexIn(g_sel, kModeFirst); m >= 0) {
                if (const int f = modehome::FoldOf(modehome::Modes(), modehome::At(m).fold); f >= 0) {
                    modehome::g_foldOpen[f] = false;
                    g_sel = kModeFoldRow + f;
                }
            }
        } else if (colorrow::IsColor(g_sel)) {
            colorrow::Press(g_sel);
        } else if (colorrow::IsSlider(g_sel) && colorrow::g_open >= 0) {
            const int p = colorrow::g_open;
            colorrow::Press(p);
            g_sel = p;
        }
    }
    PollMouse(t, pressed == 0 && acts == 0);
    NoteSelection();
}

// 'MENU: closed (rematch action)' named no page and no row, so a real Boss Match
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
        CopyMenuLabel(g_actPage, sizeof g_actPage, tab);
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
    if (hostclick::Step()) return true;  // a click on a row: its cursor is on the way there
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
    hostclick::Stop();
    // Scroll wheel belongs to the open menu even if the cursor is outside the left-docked panel (e.g. centered in 3D view).
    if (!rbox::g_on && wheelSteps != 0) {
        if (InputTrusted(1, 0, true)) ModalityToKey(0, true);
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
    if (!inPanel) { if (lClick) look::SearchFocus(false); return false; }
    if (look::g_helpDialog && !rbox::g_on) {
        if (rClick || (lClick && hit >= 0 && g_hits[hit].kind == kHitButton)) { look::g_helpDialog = false; return true; }
        return false;
    }
    if (rbox::g_on) {  // the Report box: only its buttons and keys
        if (!lClick || hit < 0) return false;
        if (g_hits[hit].kind == kHitKey) {
            if (!rbox::g_grid) return false;
            rbox::g_focus = rbox::fGrid;
            rbox::g_gr = g_hits[hit].id / rbox::kGridCols;
            rbox::g_gc = g_hits[hit].id % rbox::kGridCols;
            rbox::GridPress();
            return true;
        }
        if (g_hits[hit].kind != kHitButton) return false;
        rbox::g_grid = false;
        rbox::g_focus = g_hits[hit].id;
        rbox::Activate(g_hits[hit].id, false);
        return true;
    }
    if (InputTrusted(1, 0, true)) ModalityToKey(0, true);
    if (rClick) {
        if (g_searchFocus) { look::SearchFocus(false); return true; }
        if (hit >= 0) {
            const HitRect& r = g_hits[hit];
            if (r.kind == kHitFlatRow && g_pages.page == pModsList && look::IsGroupRow(r.id)) {
                g_sel = r.id;
                look::ToggleGroup(r.id - kModsGroupFirst, 0);
                NoteSelection();
                return true;
            }
            if (r.kind == kHitFlatRow && r.stepper) {
                g_sel = r.id;
                ChangeLogged(r.id, -1);
                NoteSelection();
                return true;
            }
            if (r.kind == kHitHostRow && r.stepper && g_rematchPage && !g_rematchAwait && (g_rematchView.flags & rmb::Open)) {
                return hostclick::Click(r.id, 2);
            }
        }
        if (g_rematchPage) PostRematchAction(rmb::Back);
        else Back();
        return true;
    }
    if (!lClick || hit < 0) { if (lClick) look::SearchFocus(false); return false; }
    const HitRect& r = g_hits[hit];
    if (r.kind != kHitSearch) look::SearchFocus(false);
    const bool canSwitchTab = !g_rematchPage || (!g_rematchFromAddon && !(g_rematchView.flags & rmb::Editing));
    switch (r.kind) {
        case kHitPackPrev: if (canSwitchTab) SwitchTab(-1); return true;
        case kHitPackNext: if (canSwitchTab) SwitchTab(1); return true;
        case kHitPack: if (canSwitchTab) SwitchToPack(r.id); return true;
        case kHitSubPrev: if (canSwitchTab) SwitchSubTab(-1); return true;
        case kHitSubNext: if (canSwitchTab) SwitchSubTab(1); return true;
        case kHitSub: if (canSwitchTab) SwitchToSub(r.id); return true;
        case kHitSearch: look::SearchFocus(true); return true;
        case kHitFilter: look::SetFilter(r.id, t); look::ClampSelection(); return true;
        case kHitSort: look::CycleSort(t); look::ClampSelection(); return true;
        case kHitCatFilter: look::CycleCatFilter(t); look::ClampSelection(); return true;
        case kHitCardExp: {
            if (g_rematchPage && !g_rematchAwait && (g_rematchView.flags & rmb::Open)) return hostclick::Click(r.id, 1);
            g_sel = r.id;
            if (g_pages.page == pModsList && r.id >= kModsOnFirst && r.id < kModsOnFirst + kModsOnMax) look::ToggleExpandMod(r.id - kModsOnFirst);
            else if (g_pages.page == pModeHome && modehome::FoldIndex(r.id) >= 0) ChangeLogged(r.id, 0);
            NoteSelection();
            return true;
        }
        case kHitScroll: {
            const bool up = my < r.y + r.h * 0.5f;
            if (!g_rematchPage) { MovePage(up ? -1 : 1); NoteSelection(); }
            else if (!g_rematchAwait && (g_rematchView.flags & rmb::Open)) PostRematchNav(up ? rmb::PageUp : rmb::PageDown);
            return true;
        }
        case kHitGroupSw: {
            g_sel = r.id;
            if (g_pages.page == pModsList && r.id >= kModsOnFirst && r.id < kModsOnFirst + kModsOnMax) ChangeLogged(r.id, 0);
            else if (g_pages.page == pModsList && look::IsGroupRow(r.id)) look::ToggleGroup(r.id - kModsGroupFirst, 0);
            NoteSelection();
            return true;
        }
        case kHitFlatRow: {
            const bool wasSel = (g_sel == r.id);
            g_sel = r.id;
            if (look::Active() && g_pages.page == pModsList && r.id >= kModsOnFirst && r.id < kModsOnFirst + kModsOnMax) {
                const int mi = r.id - kModsOnFirst;
                if (look::CanExpandMod(mi)) look::ToggleExpandMod(mi);
                else ChangeLogged(r.id, 0);
            } else if (r.stepper) {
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
            return hostclick::Click(r.id, r.stepper ? (mx >= r.valX ? (mx < r.valMidX ? 2 : 3) : 0) : 1);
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
        look::DragEnd();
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
    if (look::DragMouse(mx, my, lClick && allowActions, lDown, t)) {
        HandleMouse(mx, my, false, false, 0, moved || lDown, t, false);  // the pointer only
        return;
    }
    HandleMouse(mx, my, lClick, rClick, wheel, moved, t, allowActions);
}
