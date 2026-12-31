// ---- open / close / change ---------------------------------------------------------------------------------------------
const char* SrcName(LONG src) { return src == 1 ? g_cfg.keyName : src == 2 ? "controller gesture" : src == 3 ? "Esc x3" : "?"; }

void ClearPackSubMemory();
bool OpenTabDest(int next, const char* how);
constexpr int kMaxPacks = 48;
constexpr int kMaxPackSubs = 32;
struct PackTab {
    std::string label;
    int subs[kMaxPackSubs] = {};
    int subCount = 0;
};
int BuildPackTabs(PackTab* out, int cap);
int BuildAllPackTabs(PackTab* out, int cap);
static void EnterFirstVisibleTab();
int CurrentDest();
const char* TabName(int id);
int PageRows(int* out, bool selectable);
void EnterFirstTab() {
    ClearPackSubMemory();
    g_pages.Reset();
    if (!g_cfg.layout) {
        modtabs::ReadOn();
        modtabs::g_note[0] = 0;
        g_sel = kModsTabRow;
        EnterPage(pModsList);
        EnterFirstVisibleTab();  // [Menu] TabOrder / TabHidden may put another tab first
    } else {
        g_sel = kPageRow + pSettings;
    }
}

// test8: reopening the menu returns to where the player left it (tab, sub-tab, page, row; the scroll follows the row).
// The first open of a game session, RememberPosition=0, or a remembered tab that is gone now (Combat & Gameplay outside
// Training, Saves away from the title screen, a hidden tab) -> the first tab of the strip. Before this the open shortcut
// jumped to the Training / Boss Matches page whenever Nioh3Training reported a mode (user: "always lands on Combat practice").
struct MenuSpot {
    bool valid = false;
    bool hosted = false;
    int dest = 0;
    int sel = 0;
    menu_nav::Trail<> pages;
};
MenuSpot g_spot;
static void RememberSpot() {
    if (!g_open) return;
    g_spot.valid = true;
    g_spot.hosted = g_rematchPage;
    g_spot.dest = CurrentDest();
    g_spot.sel = g_sel;
    g_spot.pages = g_pages;
}
static bool RestoreSpot();
void Open(const char* how) {
    RefreshButtonStyle();  // UO #10
    InterlockedExchange(&g_pressed, 0);
    for (PadSlot& s : g_pad) s.latch = true;
    g_openedTick = GetTickCount64();
    g_reportAnchorTick = 0;  // GH #238: a new menu session; the Report box sets it when it opens
    InterlockedExchange(&g_open, 1);
    MessageBeep(MB_OK);  // audible confirmation of the hold gesture, even if the overlay can't draw
    if (!RestoreSpot()) EnterFirstTab();
    for (auto& repeat : g_rep) repeat = 0;
    MLOG("opened (%s) - game pad%s input is held neutral while open", how, g_keyHooked ? " and navigation-key" : "");
    inputlog::NoteMenu("open", PageName(g_pages.page), "", "", "");
}

void CloseReportBoxOnMenuClose();
void Close(const char* how) {
    RememberSpot();
    modcharts::Hide(true);
    CloseRematchHostPage();
    for (PadSlot& s : g_pad) s.latch = true;
    InterlockedOr(&g_keyLatch, (LONG)K_NAV);
    InterlockedExchange(&g_open, 0);
    SyncFreeze();
    MessageBeep(MB_ICONASTERISK);
    const bool autoSave = g_dirty && !g_ini.empty();
    MLOG("closed (%s)%s", how, autoSave ? " - auto-saving the changed settings to the ini" : "");
    inputlog::NoteMenu("close", "", "", "", "");
    if (autoSave) StartSave();  // user #13197/#13223: no Save row on the first page; every change is kept when the menu closes
    CloseReportBoxOnMenuClose();
}

#include "../menu_reportbox.h"
void CloseReportBoxOnMenuClose() { rbox::CloseBox("menu closed"); g_rbOn = 0; }

void LaunchUpdatePage() {
    if (updatecheck::RunningUnderWine()) {
        Close("showing update instructions on Wine");
        g_pressed=0; g_toggleReq=0;
        for (auto& repeat : g_rep) repeat=0;
        MLOG("update instructions: Wine uses in-game URL and path only; no external app launch");
    }
    updatecheck::OpenPage();
}

void LaunchV3ReleasePage() {
    if (updatecheck::RunningUnderWine()) {
        Close("showing v3.0.0 update instructions on Wine");
        g_pressed=0; g_toggleReq=0;
        for (auto& repeat : g_rep) repeat=0;
        MLOG("v3.0.0 update instructions: Wine uses in-game URL and path only; no external app launch");
    }
    updatecheck::OpenV3ReleasePage();
}

// user #13529: the open shortcut (Start x3, Esc x3, the menu key) opens the CURRENT mode's page: Practice / Training session (or summoned
// bosses) -> the Practice page, a Boss Match (Fight now) -> the Boss Matches page, otherwise the first page. Mode from Nioh3Training:
// Nioh3Training_SessionMode 1 Boss Match / 2 Practice, Nioh3Training_SessionActive bit 2 = summoned bosses alive. B on that page returns to the first page.
int TrainingMode() {
    static int (*mode)() = nullptr; static int (*active)() = nullptr; static ULONGLONG tried = 0;
    if (!mode && (!tried || Now() - tried > 5000)) {
        tried = Now();
        if (HMODULE m = CoreModule(L"Nioh3Training")) {
            mode = reinterpret_cast<int (*)()>(GetProcAddress(m, "Nioh3Training_SessionMode"));
            active = reinterpret_cast<int (*)()>(GetProcAddress(m, "Nioh3Training_SessionActive"));
        }
    }
    int r = mode ? mode() : 0;
    if (!r && active && (active() & 2)) r = 2;
    return r;
}
menu_mode::Selection g_modeSelection;
int g_hostTab = 0;  // #44232: hosted tab row id on screen (valid while g_rematchPage)
ULONGLONG g_hostSwitchAt = 0;  // tick of latest hosted tab entry/switch so Waiting avoids 1-frame flash
void OpenModePage(bool ready) {
    if (!ready || !g_rematchSession.load()) return;
    const int m = g_modeSelection.Reopen(TrainingMode());
    if (m != 1 && m != 2) return;
    if (PostRematchAction(m == 1 ? rmb::OpenRematch : rmb::OpenPractice) || PostRematchAction(rmb::OpenMenu)) {
        g_rematchPage = true; g_rematchOpened = false; g_hostTab = m == 1 ? kRematchRow : kPracticeRow; g_hostSwitchAt = Now();
        for (auto& repeat : g_rep) repeat = 0;
        MLOG("opened on the %s page (current mode, #13529)", m == 1 ? "Boss Matches" : "Practice");
    }
}

void CloseCover(const char* why) {
    g_coverTombstone=g_coverToken.load();g_coverTombstoneSession=g_coverSession.load();
    CloseRematchHostPage();
    for(PadSlot& p:g_pad)p.latch=false;
    g_keyLatch=0;g_pressed=0;g_toggleReq=0;for(auto& repeat:g_rep)repeat=0;g_open=0;g_coverEnabled=false;g_coverToken=0;g_coverPresented=0;
    snprintf(g_coverNotice,sizeof(g_coverNotice),"%s",why);g_coverNoticeUntil=Now()+8000;
    MLOG("transition cover closed: %s (native ownership unchanged)",why);
}
void Back() {
    if (!g_cfg.layout && g_pages.depth <= 1) { Close("B / Esc"); for (auto& repeat : g_rep) repeat = 0; return; }
    if (!g_pages.Back(g_sel)) Close("B / Esc");
    for (auto& repeat : g_rep) repeat = 0;
}

// AutoContinueLoad: live switch + the one ini key written at once on a background thread (the rest waits for 'Save to ini')
DWORD WINAPI SaveAutoContinueThread(void* p) {
    const bool on = p != nullptr;
    if (!WritePrivateProfileStringW(L"General", L"AutoContinueLoad", on ? L"1" : L"0", g_ini.c_str()))
        MLOG("save: [General] AutoContinueLoad could not be written (%lu)", GetLastError());
    else
        MLOG("save: [General] AutoContinueLoad = %d written to the ini", on ? 1 : 0);
    return 0;
}
void SetAutoContinue(bool on) {
    *g_host.autoContinue = on ? 1 : 0;
    if (HANDLE h = CreateThread(nullptr, 0, SaveAutoContinueThread, on ? (void*)1 : nullptr, 0, nullptr)) CloseHandle(h);
}

void SetLiveBool(int id, bool v) {
    switch (id) {
        case kVrr:
            if (g_host.vrrUserEnable) *g_host.vrrUserEnable = v ? 1u : 0u;
            if (!g_host.vrrOnlineState || *g_host.vrrOnlineState != 1) *g_host.vrrEnable = v ? 1u : 0u;
            break;
        case kHitStop: InterlockedExchange(reinterpret_cast<volatile LONG*>(g_host.hitStopOn), v ? 1 : 0); break;
        case kW3: InterlockedExchange(g_host.w3Enable, v ? 1 : 0); break;
        case kW3Mode: InterlockedExchange(g_host.w3UseSleep, v ? 1 : 0); break;
        case kL1: InterlockedExchange(g_host.l1Enable, v ? 1 : 0); break;
        case kF1: InterlockedExchange(g_host.fgEnable, v ? 1 : 0); break;
        case kWk: *g_host.wkEnable = v ? 1u : 0u; break;
        default: break;
    }
}

bool RemoteValue(int id, int& value);
void SyncConfigFromLive(int id) {
    std::string value;
    int number = 0;
    auto& o = osd::Overlay();
    if (id == kPos) value = osd::PositionName(o.pos);
    else if (id == kScale) value = std::to_string(o.scale);
    else if (id == kOffX || id == kOffY) value = std::to_string(id == kOffX ? o.offX : o.offY);
    else if (Available(id) && RemoteValue(id, number)) value = std::to_string(number);
    for (int i = 0; i < kConfigN; ++i) {
        if (kConfigSettings[i].legacy != id) continue;
        auto& preference = g_configValues.values[(size_t)i];
        preference.changed = false;
        if (!value.empty()) preference.text = value;
    }
}
char g_configReply[256] = "";
int g_configReplyRow = -1;
// [Debug] AssetLog row: 1 when the live setter refused (no host / assetlog not started) - the row then reads
// "(takes effect after restart)". The setter normally turns it on live between loads (assetlog::SetMode).
int g_assetLogRestart = 0;
inline bool IsAssetLogDef(const setting_ui::Def& d) { return !strcmp(d.section, "Debug") && !strcmp(d.key, "AssetLog"); }
void LogItem(int id);
void ApplyConfigValue(int index) {
    if (index < 0 || index >= kConfigN) return;
    const auto& d = kConfigSettings[index];
    const auto& v = g_configValues.values[(size_t)index].text;
    g_configReplyRow = index;
    snprintf(g_configReply, sizeof(g_configReply), "Next launch: save to ini, then restart the game.");
    if (d.apply == setting_ui::Apply::OverlayLive) {
        auto& o = osd::Overlay();
        if (!strcmp(d.key, "Brightness")) o.brightness = (float)atof(v.c_str());
        else if (!strcmp(d.key, "StartupPopup")) o.popup = atoi(v.c_str());
        else if (!strcmp(d.key, "StartupPopupSeconds")) o.popupSeconds = (float)atof(v.c_str());
        else if (!strcmp(d.key, "StartupPopupDelay")) o.popupDelay = (float)atof(v.c_str());
        snprintf(g_configReply, sizeof(g_configReply), "Overlay value applies now; save to keep it.");
    } else if (d.apply == setting_ui::Apply::MenuLive) {
        if (!strcmp(d.key, "HitStopFix")) {  // GH #159: catalog row (and 'menu set HitStopFix') -> vrr_hsOn live
            if (Available(kHitStop)) {
                SetLiveBool(kHitStop, atoi(v.c_str()) != 0);
                LogItem(kHitStop);
                snprintf(g_configReply, sizeof(g_configReply), LiveBool(kHitStop) ? "Hit slow-mo fix on now. Save to keep it." : "Hit slow-mo fix off now. Save to keep it.");
            } else
                snprintf(g_configReply, sizeof(g_configReply), "Hit-stop patch (P11) is not installed this session; save for the next launch.");
        } else if (!strcmp(d.key, "FrameWarp")) {
            fwarp::SetMode(atoi(v.c_str()));
            LogItem(kFrameWarp);
            snprintf(g_configReply, sizeof(g_configReply), fwarp::Mode() ? "Frame warp on now (auto-supports FSR Frame Gen). Save to keep it." : "Frame warp off now. Save to keep it.");
        } else if (!strcmp(d.key, "ButtonStyle")) {
            g_btnStyleIni = pad_family::ParseStyle(v.c_str());  // UO #10: Auto or an override
            RefreshButtonStyle();
            snprintf(g_configReply, sizeof(g_configReply), "Button style applies now. Save to keep it.");
        } else if (!strcmp(d.key, "ControllerDisplay")) {
            padviz::g_on = atoi(v.c_str()) ? 1 : 0;
            snprintf(g_configReply, sizeof(g_configReply), padviz::g_on ? "Controller display on (top-left). Save to keep it." : "Controller display off. Save to keep it.");
        } else if (!strcmp(d.key, "ControllerDisplaySize")) {
            padviz::g_size100 = std::clamp((int)std::lround(atof(v.c_str()) * 100.0), 50, 400);
            snprintf(g_configReply, sizeof(g_configReply), "Controller display size applies now. Save to keep it.");
        } else if (!strcmp(d.key, "ControllerDisplayX") || !strcmp(d.key, "ControllerDisplayY")) {
            const int pv = std::clamp((int)std::lround(atof(v.c_str())), -100, 100);
            (d.key[17] == 'X' ? padviz::g_posX : padviz::g_posY) = pv;
            snprintf(g_configReply, sizeof(g_configReply), "Controller display position applies now. Save to keep it.");
        } else if (!strcmp(d.key, "ControllerDisplayPressColor")) {
            padviz::g_pressRGB = padviz::PressColor(v.c_str());
            snprintf(g_configReply, sizeof(g_configReply), "Pressed-button colour applies now. Save to keep it.");
        } else if (!strcmp(d.key, "InputDisplay")) {
            inputhist::g_on = atoi(v.c_str()) ? 1 : 0;
            snprintf(g_configReply, sizeof(g_configReply), inputhist::g_on ? "Input display on. Save to keep it." : "Input display off. Save to keep it.");
        } else if (!strcmp(d.key, "InputDisplaySide")) {
            inputhist::g_side = _stricmp(v.c_str(), "Right") == 0 ? 1 : 0;
            snprintf(g_configReply, sizeof(g_configReply), "Input display side applies now. Save to keep it.");
        } else if (!strcmp(d.key, "InputDisplayRows")) {
            inputhist::g_rows = std::clamp((int)std::lround(atof(v.c_str())), inputhist::kMinRows, inputhist::kMaxRows);
            snprintf(g_configReply, sizeof(g_configReply), "Input display rows apply now. Save to keep it.");
        } else if (!strcmp(d.key, "PadDebug")) {  // #97559 catalog row for the #97485 debug lines
            paddebug::g_store.blocked.store(0u, std::memory_order_relaxed);  // no stale reason from before the toggle
            paddebug::g_on = atoi(v.c_str()) ? 1 : 0;
            snprintf(g_configReply, sizeof(g_configReply), paddebug::g_on ? "Pad debug on (Input display page). Save to keep it." : "Pad debug off. Save to keep it.");
        } else if (!strcmp(d.key, "HideGameHud")) {
            hudhide::g_want = atoi(v.c_str()) ? 1 : 0;
            snprintf(g_configReply, sizeof(g_configReply), hudhide::g_bad ? "Hide game HUD is not available on this game version." : hudhide::g_want ? "Game HUD hidden. Save to keep it." : "Game HUD shown. Save to keep it.");
        } else if (hudhide::ElemIndex(d.key) >= 0) {  // #44877
            const int on = atoi(v.c_str()) ? 1 : 0;
            hudhide::g_elemOn[hudhide::ElemIndex(d.key)] = on;
            snprintf(g_configReply, sizeof(g_configReply), (hudhide::g_idsBad || !hudhide::ElementAvailable(hudhide::ElemIndex(d.key))) ? "Per-element HUD hide is not available on this game version." : on ? "%s hidden. Save to keep it." : "%s shown. Save to keep it.", d.label + (strncmp(d.label, "Hide ", 5) ? 0 : 5));
        } else if (!strcmp(d.key, "GameMenuRepeat")) {  // #137071
            g_cfg.gmRepeat = atoi(v.c_str()) ? 1 : 0;
            snprintf(g_configReply, sizeof(g_configReply), g_cfg.gmRepeat ? "Held buttons repeat in game menus now. Save to keep it." : "Game menu hold-repeat off. Save to keep it.");
        } else if (!strcmp(d.key, "HideOverlaysInGameMenus")) {  // human #156704
            g_cfg.ovMenuHide = atoi(v.c_str()) ? 1 : 0;
            snprintf(g_configReply, sizeof(g_configReply), g_cfg.ovMenuHide ? "Mod overlays hide while a game menu is open. Save to keep it." : "Mod overlays stay on in game menus. Save to keep it.");
        } else if (!strcmp(d.key, "GameMenuRepeatSpeed")) {
            g_cfg.gmRepeatSpeed = !_stricmp(v.c_str(), "Slow") ? 0 : !_stricmp(v.c_str(), "Fast") ? 2 : 1;
            snprintf(g_configReply, sizeof(g_configReply), "Game menu repeat speed %s applies now. Save to keep it.", menurepeat::SpeedName(g_cfg.gmRepeatSpeed));
        } else if (!strcmp(d.key, "ControllerDisplayOpacity")) {
            padviz::g_opacity100 = std::clamp((int)std::lround(atof(v.c_str()) * 100.0), 20, 100);
            snprintf(g_configReply, sizeof(g_configReply), "Controller display opacity applies now. Save to keep it.");
        } else {
            g_cfg.scale = (float)atof(v.c_str());
            snprintf(g_configReply, sizeof(g_configReply), "Menu text size applies now; 0 = auto. Save to keep it.");
        }
    } else if (d.apply == setting_ui::Apply::TuningLive && IsAssetLogDef(d)) {  // assetlog::SetMode via dllmain LiveTuning
        g_assetLogRestart = !(g_host.tuning && g_host.tuning(d.liveKey, v.c_str(), g_configReply, sizeof(g_configReply)));
        if (g_assetLogRestart && (!g_host.tuning || !g_configReply[0] || !strncmp(g_configReply, "Next launch", 11)))
            snprintf(g_configReply, sizeof(g_configReply), "Asset loading log takes effect after restart. Save to keep it.");
    } else if (d.apply == setting_ui::Apply::TuningLive && g_host.tuning) {
        // Install-with-switch-off (2) means OFF now, install OFF on the next launch.
        const char* live = !strcmp(d.section, "Patches") && v == "2" ? "0" : v.c_str();
        if (!g_host.tuning(d.liveKey, live, g_configReply, sizeof(g_configReply)))
            snprintf(g_configReply, sizeof(g_configReply), "Live setter unavailable; save for the next launch.");
    }
    g_dirty = true;
    MLOG("[%s] %s requested %s - %s", d.section, d.key, v.c_str(), g_configReply);
}

void ChangeConfig(int index, int dir) {
    if (index < 0 || index >= kConfigN || !g_configValues.Change(kConfigSettings, (size_t)index, dir)) return;
    ApplyConfigValue(index);
}

// Real camera offsets are applied by CamKiProbe 1.0.21; no stick simulation.
#include "../../../shared/n3modules.h"  // N3ModW: .dll first, then the root .asi (TASK #195988)
bool CamProbeLoaded() {
    if (g_camProbePresentForTest >= 0) return g_camProbePresentForTest != 0;
    return N3ModW(L"Nioh3CamKiProbe") != nullptr;  // .dll first, then the root .asi (TASK #195988)
}
// Linux/Proton: the add-on installs its hooks only once a player is in the world (1.8.4, pad-list crash at boot); 0 until then.
// Older add-ons have no export and count as on.
bool CamProbeProtonOff() {
    HMODULE m = N3ModW(L"Nioh3CamKiProbe");  // .dll first, then the root .asi (TASK #195988)
    auto active = m ? reinterpret_cast<int(__cdecl*)()>(GetProcAddress(m, "Nioh3CamKiProbeActive")) : nullptr;
    return active && active() == 0;
}
// Nonzero distance/lens settings use calibrated references, not live per-scene defaults.
// Zero always removes the key, releasing the camera to the native game calculation.
constexpr float kCamDistDefault = 585.f, kCamDistStep = 60.f, kCamDistMin = 50.f, kCamDistMax = 4000.f;
constexpr float kCamFovDefault = 47.5f, kCamFovStep = 5.f, kCamFovMin = 20.f, kCamFovMax = 90.f;
float g_camDist = 0.f, g_camFov = 0.f;
float g_camRight = 0.f, g_camUp = 0.f;
int g_lockOn = 100;  // #178504. 100 = the game's lock-on snap.
float g_camYaw = 0.f, g_camPitch = 0.f;  // #178512. Degrees. 0 = today's camera.
constexpr float kCamMarginDefault = 15.f;  // TASK #194554 CamFloorMargin (the game's own 15-unit margin)
float g_camMargin = kCamMarginDefault;
char g_camNote[160] = "";
// #194017 [Look] color filter (psoswap_look.inc): Display Overlays rows, saved to [Look], applied live
char g_lookNote[160] = "";
int LookIni(const wchar_t* k) { return (int)GetPrivateProfileIntW(L"Look", k, 0, g_ini.c_str()); }
colorgrade::Settings LookRead() {
    colorgrade::Settings st;
    st.filter = LookIni(L"Filter"); st.saturation = LookIni(L"Saturation"); st.contrast = LookIni(L"Contrast");
    st.brightness = LookIni(L"Brightness"); st.warmth = LookIni(L"Warmth"); st.sharpen = LookIni(L"Sharpen");
    return colorgrade::Sanitize(st);
}
// regression #194439: DrawImpl reads the cache, not the ini (25 ini reads per frame). Reloaded once per menu open
// (g_openedTick) and updated on every change.
colorgrade::Settings g_lookCache;
ULONGLONG g_lookCacheTick = ~0ull;
const colorgrade::Settings& LookCached() {
    if (g_lookCacheTick != g_openedTick) { g_lookCache = LookRead(); g_lookCacheTick = g_openedTick; }
    return g_lookCache;
}
int LookValue(const colorgrade::Settings& st, int k) {
    return k == kLookFilter ? st.filter : k == kLookSat ? st.saturation : k == kLookCon ? st.contrast : k == kLookBri ? st.brightness : k == kLookWarm ? st.warmth : st.sharpen;
}
void ChangeLook(int k, int dir) {
    colorgrade::Settings st = LookRead();
    int* v = k == kLookFilter ? &st.filter : k == kLookSat ? &st.saturation : k == kLookCon ? &st.contrast : k == kLookBri ? &st.brightness : k == kLookWarm ? &st.warmth : &st.sharpen;
    const int step = k == kLookSat ? 5 : k == kLookCon ? 3 : k == kLookSharp ? 10 : 1;
    if (dir == 0) *v = 0;
    else if (k == kLookFilter) *v = (*v + (dir > 0 ? 1 : colorgrade::kFilterCount - 1)) % colorgrade::kFilterCount;
    else *v += dir > 0 ? step : -step;
    st = colorgrade::Sanitize(st);
    static const wchar_t* const kLookKeys[kLookRowN] = {L"Filter", L"Saturation", L"Contrast", L"Brightness", L"Warmth", L"Sharpen"};
    wchar_t buf[16];
    swprintf(buf, 16, L"%d", LookValue(st, k));
    WritePrivateProfileStringW(L"Look", kLookKeys[k], buf, g_ini.c_str());
    g_lookCache = st; g_lookCacheTick = g_openedTick;
    if (!psoswap::LookArmed()) {
        snprintf(g_lookNote, sizeof(g_lookNote), "Saved. Applies after one game restart (the color pass is only watched when a filter is on at start, or [Look] Live = 1).");
    } else {
        psoswap::LookApply(st.filter, st.saturation, st.contrast, st.brightness, st.warmth, st.sharpen);
        snprintf(g_lookNote, sizeof(g_lookNote), "%s. Saved. Applies in about a second.",
                 colorgrade::Active(st) ? "Color filter on" : "Color filter off (the game's own picture)");
    }
    MLOG("Look row %d -> %d", k, LookValue(st, k));
}
std::wstring CamIniPath() {
    // CamKi reads the ini beside its own DLL. The menu used to write it beside EngineFix, so a +260 never moved the camera (TASK #197037).
    wchar_t path[MAX_PATH];
    const size_t slash = g_ini.find_last_of(L"\\/");
    const std::wstring fallback = slash == std::wstring::npos ? L"" : g_ini.substr(0, slash + 1);
    if (N3ModIniW(L"Nioh3CamKiProbe", fallback.c_str(), path, MAX_PATH)) return path;
    return fallback + L"Nioh3CamKiProbe.ini";
}
void CamReadIni() {
    if (g_ini.empty()) return;
    const auto p = CamIniPath();
    auto read = [&](const wchar_t* key, float lo, float hi) {
        wchar_t v[64]; GetPrivateProfileStringW(L"CamKiProbe", key, L"0", v, 64, p.c_str());
        float f = (float)_wtof(v);
        return std::isfinite(f) ? std::min(hi, std::max(lo, f)) : 0.f;
    };
    g_camRight = read(L"CamOffsetRight", -400.f, 400.f);
    g_camUp = read(L"CamOffsetUp", -400.f, 400.f);
    g_lockOn = (int)GetPrivateProfileIntW(L"CamKiProbe", L"LockOnStrength", 100, p.c_str());
    if (g_lockOn < 0) g_lockOn = 0;
    if (g_lockOn > 100) g_lockOn = 100;
    g_camYaw = read(L"CamYawDeg", -180.f, 180.f);
    g_camPitch = read(L"CamPitchDeg", -80.f, 80.f);
    {
        wchar_t v[64]; GetPrivateProfileStringW(L"CamKiProbe", L"CamFloorMargin", L"15", v, 64, p.c_str());
        const float f = (float)_wtof(v);
        g_camMargin = std::isfinite(f) ? std::min(100.f, std::max(0.f, f)) : kCamMarginDefault;
    }
    g_camDist = read(L"CamDist", 0.f, 4000.f);
    g_camFov = read(L"CamFovDeg", 0.f, 90.f);
}
bool CamAny() { return g_camDist > 0.f || g_camFov > 0.f || g_camRight != 0.f || g_camUp != 0.f || g_lockOn != 100 || g_camYaw != 0.f || g_camPitch != 0.f || g_camMargin != kCamMarginDefault; }
void CamWriteIni() {
    if (g_ini.empty()) return;
    const auto p = CamIniPath();
    wchar_t v[32];
    auto put = [&](const wchar_t* key, bool on, float val, const wchar_t* fmt) {
        swprintf(v, 32, fmt, val);
        WritePrivateProfileStringW(L"CamKiProbe", key, on ? v : nullptr, p.c_str());
    };
    put(L"CamDist", g_camDist > 0.f, g_camDist, L"%.0f");
    put(L"CamFovDeg", g_camFov > 0.f, g_camFov, L"%.1f");
    put(L"CamOffsetRight", g_camRight != 0.f, g_camRight, L"%.0f");
    put(L"CamOffsetUp", g_camUp != 0.f, g_camUp, L"%.0f");
    put(L"CamYawDeg", g_camYaw != 0.f, g_camYaw, L"%.0f");
    put(L"CamPitchDeg", g_camPitch != 0.f, g_camPitch, L"%.0f");
    put(L"CamFloorMargin", g_camMargin != kCamMarginDefault, g_camMargin, L"%.0f");
    swprintf(v, 32, L"%d", g_lockOn);
    WritePrivateProfileStringW(L"CamKiProbe", L"LockOnStrength", v, p.c_str());
}
// Always land on the unset center, including when coming from an old absolute
// INI value or an asymmetric clamped endpoint that is not a multiple of the step.
float CamStep(float value, int dir, float step, float lo, float hi) {
    if (!dir) return 0.f;
    if ((value < 0.f && dir > 0 && value >= -step) ||
        (value > 0.f && dir < 0 && value <= step)) return 0.f;
    return std::clamp(value + (dir < 0 ? -step : step), lo, hi);
}
float CamValue(int which) {
    if (which == kCamRight) return g_camRight;
    if (which == kCamUp) return g_camUp;
    if (which == kCamDistance) return g_camDist > 0.f ? g_camDist - kCamDistDefault : 0.f;
    return g_camFov > 0.f ? g_camFov - kCamFovDefault : 0.f;
}
void ChangeCamera(int which, int dir) {
    CamReadIni();
    if (which == kCamRight || which == kCamUp) {
        float& value = which == kCamRight ? g_camRight : g_camUp;
        value = CamStep(value, dir, 20.f, -400.f, 400.f);
    } else if (which == kCamDistance || which == kCamLens) {
        const bool distance = which == kCamDistance;
        const float ref = distance ? kCamDistDefault : kCamFovDefault;
        const float v = CamStep(CamValue(which), dir, distance ? kCamDistStep : kCamFovStep,
            (distance ? kCamDistMin : kCamFovMin) - ref, (distance ? kCamDistMax : kCamFovMax) - ref);
        (distance ? g_camDist : g_camFov) = v == 0.f ? 0.f : ref + v;
    } else if (which == kCamReset && dir == 0) {
        g_camDist = g_camFov = g_camRight = g_camUp = g_camYaw = g_camPitch = 0.f;
        g_camMargin = kCamMarginDefault;
        g_lockOn = 100;
    } else return;
    snprintf(g_camNote, sizeof(g_camNote), "Saved. Applies within 2 s. Zero releases the selected override to the game's own camera.");
    CamWriteIni();
}

// #79098: value writes only, safe on this thread. The file write waits for the menu's normal background save.
void VrsValuesChanged() {
    g_bootVrs = g_vrsVals.mode != 0;
    g_vrsEdited = true;
    g_dirty = true;
    gpuopt::VrsSetLive(g_vrsVals);
}
#include "../menu_defaults_impl.h"

bool IsHostedRow(int id) {
    return id == kRematchRow || id == kPracticeRow || id == kPlayerRow || id == kStyleRow || id == kSoulCoresRow || id == kWeaponsRow || id == kBossRushRow;
}
void HostedActions(int id, rmb::Action& openAct, rmb::Action& resumeAct) {
    if (id == kRematchRow) { openAct = rmb::OpenRematch; resumeAct = rmb::ResumeRematch; }
    else if (id == kPracticeRow) { openAct = rmb::OpenPractice; resumeAct = rmb::ResumePractice; }
    else if (id == kPlayerRow) { openAct = rmb::OpenPlayer; resumeAct = rmb::ResumePlayer; }
    else if (id == kStyleRow) { openAct = rmb::OpenStyle; resumeAct = rmb::ResumeStyle; }
    else if (id == kSoulCoresRow) { openAct = rmb::OpenSoulCores; resumeAct = rmb::ResumeSoulCores; }
    else if (id == kBossRushRow) { openAct = rmb::OpenBossRush; resumeAct = rmb::ResumeBossRush; }
    else { openAct = rmb::OpenWeapons; resumeAct = rmb::ResumeWeapons; }
}
// dir: -1 left, +1 right, 0 = A / Enter
bool g_resumeHosted = false;  // #79226: set by SwitchTab while it opens a hosted tab
void Change(int id, int dir) {
    if (id == kResetPageRow || id == kCamRowFirst + kCamReset) { if (!dir) ResetCurrentPage(); return; }
    if(id==kSaveFilesRow){
        if(!dir&&(savefiles::Pending()||savefiles::ActionAllowed("open-menu"))){
            g_saveConfirm=0;g_saveName.clear();if(!savefiles::Pending())savefiles::RefreshSlots();EnterPage(pSaveFiles);
        }return;
    }
    if(id==kSaveCancelRow){if(!dir){savefiles::CancelPending();g_saveConfirm=0;}return;}
    if(id>=kSaveNamedFirst&&id<kSaveNamedFirst+savefiles::kMaxSlots){
        if(!dir&&!savefiles::Pending()&&savefiles::ActionAllowed("select-named-save")){
            const char* name=savefiles::SlotName(id-kSaveNamedFirst);
            if(*name&&!savefiles::IsActive(id-kSaveNamedFirst)){
                const auto now=Now();
                if(g_saveConfirm==id&&now-g_saveConfirmAt<5000){g_saveName=name;g_saveConfirm=0;if(savefiles::LiveAvailable())savefiles::QueueLive(name);else{g_saveConfirm=0;EnterPage(pSaveActions);}}
                else{g_saveConfirm=id;g_saveConfirmAt=now;}
            }
        }return;
    }
    if(id==kSaveLiveRow){if(!dir&&!savefiles::Pending()&&!g_saveName.empty())savefiles::QueueLive(g_saveName.c_str());g_saveConfirm=0;return;}
    if(id==kSaveOpenRow){if(!dir)savefiles::OpenFolder();return;}
    if(id==kSaveRefreshRow){if(!dir&&!savefiles::Pending()){savefiles::RefreshSlots();g_saveConfirm=0;}return;}
    if(id==kSaveBackupRow||id==kSaveSwitchRow){
        if(dir||savefiles::Pending()||!savefiles::ActionAllowed(id==kSaveBackupRow?"confirm-backup":"confirm-switch")){g_saveConfirm=0;return;}
        const auto now=Now();
        if(g_saveConfirm==id&&now-g_saveConfirmAt<5000){
            if(id==kSaveBackupRow)savefiles::QueueNewBackup();
            else if(!g_saveName.empty())savefiles::QueueNamed(g_saveName.c_str(),false);
            g_saveConfirm=0;
        }else{g_saveConfirm=id;g_saveConfirmAt=now;}
        return;
    }
    if (IsHostedRow(id)) {
        rmb::Action openAct = rmb::OpenMenu, resumeAct = rmb::OpenMenu;
        HostedActions(id, openAct, resumeAct);
        if (dir == 0 && RefreshRematchHost(Now()) &&
            ((g_resumeHosted && PostRematchAction(resumeAct)) || PostRematchAction(openAct) || PostRematchAction(rmb::OpenMenu))) {
            g_rematchPage = true; g_rematchOpened = false; g_hostTab = id; g_hostSwitchAt = Now();
            if (id == kRematchRow || id == kPracticeRow) g_modeSelection.Choose(id == kRematchRow ? 1 : 2, TrainingMode());
            for (auto& repeat : g_rep) repeat = 0;
        }
        return;
    }
    if (id == kModMenuRow) {  // jump back to the first tab
        if (dir == 0) { EnterFirstTab(); for (auto& repeat : g_rep) repeat = 0; MLOG("Mod menu row: first tab"); }
        return;
    }
    if (id == kCloseTopRow) { if (dir == 0) Close("Close row"); return; }
    if (id == kUpdatePageRow) { if (dir == 0) LaunchUpdatePage(); return; }
    if (id == kModsTabRow) { if (dir >= 0) { modtabs::ReadOn(); modtabs::g_note[0] = 0; EnterPage(pModsList); } return; }  // TASK #197309
    if (id >= kModsOnFirst && id < kModsOnFirst + kModsOnMax) { ModsRowToggle(id - kModsOnFirst, dir); return; }  // + live meter on/off (human 2026-12-19)
    if (id >= kModTabFirst && id < kModTabFirst + kModTabMax) {
        if (dir >= 0 && id - kModTabFirst < modtabs::TabCount()) { g_modTab = id - kModTabFirst; modtabs::ReadVals(g_modTab); EnterPage(pModPage); }
        return;
    }
    if (id >= kModItemFirst && id < kModItemFirst + kModItemMax) { modtabs::ChangeRow(g_modTab, id - kModItemFirst, dir); return; }
    if (id == kMenuLayoutTabRow) { if (dir >= 0) EnterPage(pMenuLayout); return; }
    if (id == kMenuDockRow) {
        g_cfg.panelDock = dir == 0 ? (g_cfg.panelDock + 1) % 3 : (g_cfg.panelDock + (dir > 0 ? 1 : 2)) % 3;
        g_cfg.panelPosX = 0;  // snapping to a new side resets manual horizontal nudge
        g_dirty = true;
        MLOG("Menu layout: dock -> %s", g_cfg.panelDock == 1 ? "Left" : g_cfg.panelDock == 2 ? "Center" : "Right");
        return;
    }
    if (id == kMenuWidthRow) {
        g_cfg.panelCols = dir == 0 ? 84 : std::clamp(g_cfg.panelCols + (dir > 0 ? 4 : -4), 58, 104);
        g_dirty = true;
        MLOG("Menu layout: width -> %d cols", g_cfg.panelCols);
        return;
    }
    if (id == kMenuHeightRow) {
        g_cfg.panelHeightPct = dir == 0 ? 66 : std::clamp(g_cfg.panelHeightPct + (dir > 0 ? 4 : -4), 50, 90);
        g_dirty = true;
        MLOG("Menu layout: height -> %d%%", g_cfg.panelHeightPct);
        return;
    }
    if (id == kMenuPosXRow) {
        g_cfg.panelPosX = dir == 0 ? 0 : std::clamp(g_cfg.panelPosX + (dir > 0 ? 5 : -5), -100, 100);
        g_dirty = true;
        MLOG("Menu layout: offset X -> %d%%", g_cfg.panelPosX);
        return;
    }
    if (id == kMenuPosYRow) {
        g_cfg.panelPosY = dir == 0 ? 0 : std::clamp(g_cfg.panelPosY + (dir > 0 ? 5 : -5), 0, 100);
        g_dirty = true;
        MLOG("Menu layout: offset Y -> %d%%", g_cfg.panelPosY);
        return;
    }
    if (id == kMenuResetRow) {
        if (dir == 0) {
            g_cfg.panelCols = 84;
            g_cfg.panelDock = 0;
            g_cfg.panelPosX = 0;
            g_cfg.panelPosY = 0;
            g_cfg.panelHeightPct = 66;
            g_cfg.scale = 0.f;
            for (int i = 0; i < kConfigN; ++i)
                if (!strcmp(kConfigSettings[i].section, "Menu") && !strcmp(kConfigSettings[i].key, "Scale")) {
                    g_configValues.values[(size_t)i].text = "0";
                    g_configValues.values[(size_t)i].changed = true;
                }
            g_dirty = true;
            MLOG("Menu layout: reset to defaults (Right, 84 cols, 66%% height, auto text size)");
        }
        return;
    }
    if (id >= kTabOrderRowFirst && id < kTabOrderRowFirst + kTabOrderRowMax) {  // Menu -> Mod Menu: Top tabs
        PackTab all[kMaxPacks];
        const int n = BuildAllPackTabs(all, kMaxPacks);
        const int i = id - kTabOrderRowFirst;
        if (i >= n) return;
        const std::string label = all[i].label;
        if (dir == 0) {
            if (taborder::Same(label, taborder::kLocked)) {
                MLOG("Menu tabs: %s can't be hidden", label.c_str());
                return;
            }
            g_cfg.tabHidden = taborder::Toggle(g_cfg.tabHidden, label);
            MLOG("Menu tabs: %s %s", label.c_str(), taborder::Hidden(g_cfg.tabHidden, label) ? "hidden" : "shown");
        } else {
            std::vector<std::string> cur;
            for (int j = 0; j < n; ++j) cur.push_back(all[j].label);
            g_cfg.tabOrder = taborder::Move(cur, label, dir);
            const int j = i + (dir < 0 ? -1 : 1);
            if (j >= 0 && j < n) g_sel = kTabOrderRowFirst + j;  // the selection follows the moved tab
            MLOG("Menu tabs: %s moved %s", label.c_str(), dir < 0 ? "earlier" : "later");
        }
        g_dirty = true;
        return;
    }
    if (id == kTabOrderResetRow) {
        if (dir == 0) {
            g_cfg.tabOrder.clear();
            g_cfg.tabHidden.clear();
            g_dirty = true;
            MLOG("Menu tabs: default order, all shown");
        }
        return;
    }
    if (id == kReportTabRow) { if (dir >= 0) EnterPage(pReportTab); return; }
    if (id == kHotkeysTabRow) { if (dir >= 0) { hotkeys::Refresh(); EnterPage(pHotkeys); } return; }
    if (id >= kHotkeyRowFirst && id < kHotkeyRowFirst + kHotkeyRowMax) { if (dir == 0) hotkeys::Refresh(); return; }
    if (id == kOutfitsTabRow) { if (dir >= 0) { outfits::Refresh(); if (g_pages.page != pOutfits) EnterPage(pOutfits); } return; }
    if (id == kOutfitOrigRow) { if (dir == 0) outfits::RequestOriginal(-1); return; }
    if (id >= kOutfitRowFirst && id < kOutfitRowFirst + kOutfitRowMax) { if (dir == 0 && id - kOutfitRowFirst < outfits::g_count) outfits::RequestSet(id - kOutfitRowFirst); return; }
    if (id >= kOutfitSecFirst && id < kOutfitSecFirst + kOutfitSecMax) {  // fold / open a section: A toggles, Left folds, Right opens
        bool& c = outfits::g_collapsed[id - kOutfitSecFirst];
        c = dir == 0 ? !c : dir < 0;
        return;
    }
    if (id >= kOutfitSlotOrigFirst && id < kOutfitSlotOrigFirst + 5) { if (dir == 0) outfits::RequestOriginal(id - kOutfitSlotOrigFirst); return; }
    if (id >= kOutfitPieceFirst && id < kOutfitPieceFirst + kOutfitPieceMax) {
        const int g = (id - kOutfitPieceFirst) / kOutfitRowMax, i = (id - kOutfitPieceFirst) % kOutfitRowMax;
        if (dir == 0 && i < outfits::g_count) {
            if (g < 5) outfits::RequestPiece(i, g);
            else outfits::RequestSet(i);  // Other: no pieces listed; says why nothing can be shown
        }
        return;
    }
    if (id == kQolTabRow) { if (dir >= 0) EnterPage(pQolGeneral); return; }
    if (id == kPtclTabRow) { if (dir >= 0) EnterPage(pQolParticles); return; }
    if (id == kPatchNotesRow) { if (dir >= 0) { LoadPatchOwnRefs(); EnterPage(pPatchNotes); } return; }
    if (id >= kPatchRelFirst && id < kPatchRelFirst + patchnotes::kReleaseN) {
        if (dir >= 0) { g_patchRel = id - kPatchRelFirst; EnterPage(pPatchRelease); }
        return;
    }
    if (id >= kPatchLineFirst && id < kPatchLineFirst + kPatchLineMax) return;  // reading rows
    if (id == kReverseModsRow) { if (dir == 0) DoReverseMods(Now()); return; }
    if (id == kReportRow) { if (dir == 0) { MarkReportAnchor(); rbox::OpenBox(g_okFromPad); g_rbOn = 1; } return; }  // #64882: the text box; its last row is the old DoReport
    if (id >= kPsRowFirst && id < kPsRowFirst + kPsToggleN) { ChangePs(id - kPsRowFirst); return; }
    if (id == kPsAllRowsRow || id == kPsAllKeysRow) { ChangePsMaster(id == kPsAllKeysRow, dir); return; }
    if (id == kTimeOfDayRow || id == kWeatherRow) { ChangeSky(id, dir); return; }
    if (id >= kLookRowFirst && id < kLookRowFirst + kLookRowN) { ChangeLook(id - kLookRowFirst, dir); return; }
    if (id == kPlayerLogRow) { ChangePlayerLog(dir); return; }
    if (id == kBossKiDrainRow) { ChangeBossKiDrain(dir); return; }  // #177741
    if (id == kHoldKiBreakRow) { ChangeHoldKiBreak(dir); return; }  // #177741
    if (id == kShareDataRow) {  // A flips, Right = ON, Left = OFF
        const bool on = dir > 0 ? true : dir < 0 ? false : !crashupload::ShareData();
        if (on != crashupload::ShareData()) crashupload::SetShareData(on);
        MLOG("Share data row -> %d", on ? 1 : 0);
        return;
    }
    if (id == kVrsPageRow) { if (dir >= 0 && gpuopt::VrsSupport() >= 0) { g_vrsAdvanced = vrsmenu::LevelOf(g_vrsVals) == vrsmenu::kLevelCustom && vrsmenu::StrengthOf(g_vrsVals) < 0; EnterPage(pVrsTune); } return; }
    if (id >= kVrsRowFirst && id < kVrsRowFirst + vrsmenu::kRowN) {
        if (id == kVrsRowFirst + vrsmenu::kRowAdvanced) { g_vrsAdvanced = !g_vrsAdvanced; return; }
        if (vrsmenu::Step(g_vrsVals, id - kVrsRowFirst, dir)) { g_vrsPresetOn = false; VrsValuesChanged(); }
        return;
    }
    if (id >= kCamRowFirst && id < kCamRowFirst + kCamRowN) {
        if (id != kCamRowFirst + kCamReset && !CamProbeLoaded()) {
            snprintf(g_camNote, sizeof(g_camNote), "Needs the CamKiProbe add-on. Nioh3CamKiProbe.asi is not loaded, so this row does nothing.");
            return;
        }
        if (id != kCamRowFirst + kCamReset && CamProbeProtonOff()) {
            snprintf(g_camNote, sizeof(g_camNote), "Linux/Proton: the camera turns on once you are in the world (or OnProton=2 in Nioh3CamKiProbe.ini switched it off).");
            return;
        }
        ChangeCamera(id - kCamRowFirst, dir);
        return;
    }
    if (id == kLockOnCamRow) {  // #178504
        if (!CamProbeLoaded()) {
            snprintf(g_camNote, sizeof(g_camNote), "Needs the CamKiProbe add-on. Nioh3CamKiProbe.asi is not loaded, so this row does nothing.");
            return;
        }
        if (CamProbeProtonOff()) {
            snprintf(g_camNote, sizeof(g_camNote), "Linux/Proton: the camera turns on once you are in the world (or OnProton=2 in Nioh3CamKiProbe.ini switched it off).");
            return;
        }
        CamReadIni();
        if (dir == 0) g_lockOn = 100;
        else if (dir > 0) g_lockOn = (std::min)(100, (g_lockOn / 10 + 1) * 10);
        else g_lockOn = (std::max)(0, ((g_lockOn + 9) / 10 - 1) * 10);
        if (g_lockOn <= 0) snprintf(g_camNote, sizeof(g_camNote), "Lock-on no longer moves the camera. Saved. Applies within 2 s.");
        else if (g_lockOn >= 100) snprintf(g_camNote, sizeof(g_camNote), "Lock-on camera is the game's own snap. Saved. Applies within 2 s.");
        else snprintf(g_camNote, sizeof(g_camNote), "Lock-on moves the camera %d%% of the way. Saved. Applies within 2 s.", g_lockOn);
        CamWriteIni();
        return;
    }
    if (id == kCamMarginRow) {  // TASK #194554
        if (!CamProbeLoaded()) {
            snprintf(g_camNote, sizeof(g_camNote), "Needs the CamKiProbe add-on. Nioh3CamKiProbe.asi is not loaded, so this row does nothing.");
            return;
        }
        CamReadIni();
        g_camMargin = dir == 0 ? kCamMarginDefault : std::clamp(g_camMargin + (dir < 0 ? -5.f : 5.f), 0.f, 100.f);
        snprintf(g_camNote, sizeof(g_camNote), "Moved camera keeps %.0f units from floors and walls%s. Saved. Applies within 2 s.", g_camMargin,
                 g_camMargin == kCamMarginDefault ? " (default)" : "");
        CamWriteIni();
        return;
    }
    if (id == kCamYawRow || id == kCamPitchRow) {  // #178512
        if (!CamProbeLoaded()) {
            snprintf(g_camNote, sizeof(g_camNote), "Needs the CamKiProbe add-on. Nioh3CamKiProbe.asi is not loaded, so this row does nothing.");
            return;
        }
        if (CamProbeProtonOff()) {
            snprintf(g_camNote, sizeof(g_camNote), "Linux/Proton: the camera turns on once you are in the world (or OnProton=2 in Nioh3CamKiProbe.ini switched it off).");
            return;
        }
        CamReadIni();
        float& value = id == kCamYawRow ? g_camYaw : g_camPitch;
        const float lim = id == kCamYawRow ? 180.f : 80.f;
        value = CamStep(value, dir, 5.f, -lim, lim);
        if (value == 0.f) snprintf(g_camNote, sizeof(g_camNote), "%s is the game's own camera. Saved. Applies within 2 s.", id == kCamYawRow ? "Rotate" : "Tilt");
        else snprintf(g_camNote, sizeof(g_camNote), "%s %+.0f degrees. Saved. Applies within 2 s.", id == kCamYawRow ? "Rotate" : "Tilt", value);
        CamWriteIni();
        return;
    }
    if (id == kFrameMeterRow) { ChangeFrameMeter(); return; }
    if (id == kFrameMeterStyleRow) { ChangeFrameMeterStyle(dir); return; }
    if (id == kFrameMeterSizeRow) { ChangeFrameMeterSize(dir); return; }
    if (FrameMeterPlaceWhat(id) >= 0) { ChangeFrameMeterPlace(id, dir); return; }
    if (id == kKiWindowRow) { ChangeKiWindow(); return; }
    if (id >= kSettingRow && id < kSettingRow + kConfigN) { ChangeConfig(id - kSettingRow, dir); return; }
    if (id >= kCount) {
        if (dir != 0) return;
        if (id == kBackRow) Back();
        else if (id < kBackRow) EnterPage(id - kPageRow);
        return;
    }
    if (ReadOnly(id)) return;
    if (id == kSave) {
        if (dir == 0) StartSave();
        return;
    }
    if (id == kClose) {
        if (dir == 0) Close("Close menu item");
        return;
    }
    if (id == kPage) {
        g_page ^= 1;
        MLOG("settings page -> %s", FlatPageName());
        return;
    }
    if (!Available(id)) return;
    osd::OverlaySettings& o = osd::Overlay();
    if (IsExp(id)) {
        const int e = id - kXW6;
        if (volatile uint32_t* sw = g_host.exp[e].enable) {
            *sw = *sw ? 0u : 1u;
            g_expIni[e] = *sw ? 1 : 0;
        } else {
            g_expIni[e] = !g_expIni[e];
        }
    } else if (IsEp(id)) {  // 1.7.59: Left/Right step the level, A cycles (wraps to the game's value)
        const int e = id - kEp0, nl = extraperf::Levels(e), l = extraperf::Level(e);
        extraperf::SetLevel(e, dir == 0 ? (l + 1) % nl : std::clamp(l + dir, 0, nl - 1));
    } else if (id == kEpPre) {  // next / previous preset, applied at once (Handheld order: Balanced -> Performance -> 60)
        static const int kPreOrder[extraperf::kNumPresets] = {
            extraperf::kPresetGame, extraperf::kPresetPerformance, extraperf::kPresetPotato,
            extraperf::kPresetRisky, extraperf::kPresetExtreme, extraperf::kPresetExtremeHQ,
            extraperf::kPresetHandheldBalanced, extraperf::kPresetHandheld, extraperf::kPresetHandheld60};
        const int m = extraperf::MatchPreset();
        int idx = 0;
        for (int i = 0; i < extraperf::kNumPresets; ++i) if (kPreOrder[i] == m) { idx = i; break; }
        g_selectedEpPreset = kPreOrder[(idx + (dir < 0 ? extraperf::kNumPresets - 1 : 1)) % extraperf::kNumPresets];
        extraperf::ApplyPreset(g_selectedEpPreset);
        if (extraperf::PresetWantsWorldShading(g_selectedEpPreset) && !g_bootVrs) {  // #150301/#151155: Handheld presets include VRS 70 (glitter guard + chars sharp)
            g_vrsPresetOn = false; g_vrsVals = vrsmenu::Values{}; g_vrsVals.mode = 1; g_vrsVals.wide = extraperf::kHandheldVrsWide;
            VrsValuesChanged();
            g_vrsFromHandheld = true;
        } else if (!extraperf::PresetWantsWorldShading(g_selectedEpPreset) && g_vrsFromHandheld) {  // #150788 leaving Handheld undoes its VRS
            g_vrsPresetOn = false; g_vrsVals.mode = 0;
            VrsValuesChanged();
            g_vrsFromHandheld = false;
        }
    } else if (id == kVrs && dir != 0) {  // #151081 Left/Right = the Off + 1-6 strength slider (human #150939)
        g_vrsFromHandheld = false;
        if (vrsmenu::Step(g_vrsVals, vrsmenu::kRowStrength, dir)) { g_vrsPresetOn = false; VrsValuesChanged(); }
    } else if (id == kVrs) {
        g_vrsFromHandheld = false;  // manual World shading choice wins
        g_vrsPresetOn = !g_bootVrs;
        if (g_vrsPresetOn) { g_vrsVals = vrsmenu::Values{}; g_vrsVals.mode = 1; g_vrsVals.wide = vrsmenu::kWideSharpChars; }  // #151155 2x2 + glitter guard + sharp chars (70)
        else g_vrsVals.mode = 0;
        VrsValuesChanged();
    } else if (id == kRd) {  // left/right steps 0.05; A returns to 1.00. Falls through so the ini is marked dirty.
        extraperf::StepRd(dir);
    } else if (id == kPam) {  // #151195 (hidden row): Left/Right steps the Particles level; A returns to full. Falls through so the ini is marked dirty.
        extraperf::StepPam(dir);
    } else if (id == kPvis) {  // Left/Right 100 / 60 / 35 / 15 / 5; A returns to 100. Falls through so the ini is marked dirty.
        extraperf::StepPvis(dir);
    } else if (id == kPsize) {  // Left/Right 100 / 80 / 60 / 40 / 25; A returns to 100. Falls through so the ini is marked dirty.
        extraperf::StepPsize(dir);
    } else if (id == kSharp) {  // #67772: Left/Right step, A cycles (wraps to the game's value)
        const int l = extraperf::SharpLevel(), nl = extraperf::kSharpLevels;
        extraperf::SetSharpLevel(dir == 0 ? (l + 1) % nl : std::clamp(l + dir, 0, nl - 1));
    } else if (id == kGpu) {
        gpuopt::SetBatching(!gpuopt::Batching());
    } else if (id == kGR2a || id == kGR2b || id == kGR1) {
        gpuopt::SetRewrite(id - kGR2a, !gpuopt::Rewrite(id - kGR2a));
    } else
    switch (id) {
        case kLat: {
            int v = o.maxLatency;
            if (dir == 0) v = v ? 0 : 1;
            else v = (v + (dir > 0 ? 1 : 3)) % 4;
            o.maxLatency = v;
            break;
        }
        case kFrameWarp:
            fwarp::SetMode(fwarp::Mode() ? 0 : 1);
            break;
        case kVrr: case kHitStop: case kW3: case kW3Mode: case kL1: case kF1: case kWk: SetLiveBool(id, !LiveBool(id)); break;
        case kR1: {
            int v = (int)*g_host.r1Timeout;
            if (dir == 0) v = v ? 0 : (int)(g_host.r1Default ? g_host.r1Default : 2);
            else v = std::clamp(v + dir, 0, 16);
            *g_host.r1Timeout = (uint32_t)v;
            break;
        }
        case kFps: o.fpsCounter = !o.fpsCounter; break;
        case kAutoCont: SetAutoContinue(*g_host.autoContinue == 0); break;
        case kFreeze: g_cfg.freezeGame = !g_cfg.freezeGame; break;
        case kHint: g_cfg.pauseHint = (g_cfg.pauseHint + (dir < 0 ? 2 : 1)) % 3; break;  // Always -> Off -> In game menus
        case kFrameTime: o.frameTime = !o.frameTime; break;
        case kSpeed: o.speed = !o.speed; break;
        case kPos: o.pos = (o.pos + (dir < 0 ? 3 : 1)) & 3; break;
        case kOffX: case kOffY: {
            int& v = id == kOffX ? o.offX : o.offY;
            if (!o.offUser) {  // first nudge: take over the current effective values
                o.offX = osd::OffsetX();
                o.offY = osd::OffsetY();
                o.offUser = true;
            }
            if (dir == 0) v = id == kOffX ? 0 : osd::DefaultOffsetY(o.pos);
            else v = std::clamp(v + (dir < 0 ? -20 : 20), id == kOffX ? -1900 : -1060, id == kOffX ? 1900 : 1060);
            break;
        }
        case kPerfNote: return;
        case kScale: {
            float v = o.scale + (dir < 0 ? -0.5f : 0.5f);
            if (dir == 0 && v > 6.0f) v = 0.5f;
            o.scale = std::clamp(std::round(v * 2.0f) / 2.0f, 0.5f, 6.0f);
            break;
        }
        case kWorkerCap: {
            int v = g_bootWorkerCap;
            if (dir == 0) v = v ? 0 : 10;
            else if (dir > 0) v = v ? std::min(v + 1, 31) : 6;
            else v = v > 6 ? v - 1 : 0;
            g_bootWorkerCap = v;
            break;
        }
        case kP12: g_bootP12 = !g_bootP12; break;
        case kL1Wine: g_bootL1Wine = !g_bootL1Wine; break;
        case kFgWine: g_bootFgWine = !g_bootFgWine; break;
        case kFwp: g_bootFwp = g_bootFwp ? 0 : 1; break;
        case kFgQueue: g_bootFgQueue = g_bootFgQueue ? 0 : 1; break;
        default: return;
    }
    SyncConfigFromLive(id);
    g_dirty = true;
    char v[64];
    uint32_t c;
    Value(id, v, sizeof(v), c);
    MLOG("%s%s%s -> %s", kItems[id].plain, kItems[id].tech[0] ? " " : "", kItems[id].tech, v);
}

void Move(int dir) {
    int rows[kMenuRowCap];
    const int n = PageRows(rows, true);
    if (!n) return;
    int pos = 0;
    for (int i = 0; i < n; ++i) if (rows[i] == g_sel) pos = i;
    g_sel = rows[menu_nav::Wrap(pos, dir, n)];
}

void MovePage(int dir) {
    int rows[kMenuRowCap];
    const int n = PageRows(rows, true);
    if (!n) return;
    int pos = 0;
    for (int i = 0; i < n; ++i) if (rows[i] == g_sel) pos = i;
    g_sel = rows[menu_nav::PageStep(pos, dir * 10, n)];
}

// Modpack-aware 2-level navigation:
// - Row 1 (LB / RB): Main Modpack tabs mirroring Mod Forge (Engine Fix, QoL & Visuals, HUD & Meters, Combat & Gameplay,
//   custom mod packs or standalone installed mods, Mods, Saves, Menu, Report, Notes).
// - Row 2 (LT / RT or [ / ]): Sub-tabs inside any pack that has 2+ mods/sections (hidden on 1-sub packs).
bool IsTabRow(int id) { return IsHostedRow(id) || id == kSaveFilesRow || id == kPatchNotesRow || (id >= kPageRow && id < kBackRow) ||
                               id == kModsTabRow || id == kMenuLayoutTabRow || id == kReportTabRow || id == kHotkeysTabRow || id == kOutfitsTabRow || id == kQolTabRow || id == kPtclTabRow ||
                               (id >= kModTabFirst && id < kModTabFirst + kModTabMax); }
int TabRows(int* out) {
    const int page = g_pages.page;
    g_pages.page = pRoot;  // PageRows describes the current page; borrow the first page's list (Present thread only)
    int rows[kMenuRowCap];
    const int n = PageRows(rows, true);
    g_pages.page = page;
    int k = 0;
    for (int i = 0; i < n; ++i)
        if (IsTabRow(rows[i]) && (rows[i] != kSaveFilesRow || savefiles::Pending() || savefiles::Allowed())) out[k++] = rows[i];  // #79548: Saves is on the strip only while its page can stay open
    return k;
}
const char* TabName(int id) {
    if (id == kModsTabRow) return "Mods";  // TASK #197309
    if (id == kMenuLayoutTabRow) return "Mod Menu";
    if (id == kReportTabRow) return "Report & Support";
    if (id == kHotkeysTabRow) return "Active Hotkeys";
    if (id == kOutfitsTabRow) return "Outfits";
    if (id == kQolTabRow) return "QoL Settings";
    if (id == kPtclTabRow) return "Particles";
    if (id == kStyleRow) return "Style Meter";
    if (id == kSoulCoresRow) return "Soul Cores";
    if (id == kWeaponsRow) return "Extra Weapons";
    if (id == kBossRushRow) return "Boss Rush";
    if (id >= kModTabFirst && id < kModTabFirst + kModTabMax) return ModTabTitle(id - kModTabFirst);
    return id == kPatchNotesRow ? "Patch notes" : id == kRematchRow ? "Boss Matches" : id == kPracticeRow ? "Training" : id == kPlayerRow ? "Player" : id == kSaveFilesRow ? "Save files" : PageName(id - kPageRow);
}
// Short label for sub-tabs and standalone 1-sub pack tabs
const char* TabShort(int id) {
    if (!id) return "Presets";
    if (id == kRematchRow) return "Boss Matches";
    if (id == kPlayerRow) return "Player";
    if (id == kPracticeRow) return "Training";
    if (id == kStyleRow) return "Style Meter";
    if (id == kSoulCoresRow) return "Soul Cores";
    if (id == kWeaponsRow) return "Extra Weapons";
    if (id == kBossRushRow) return "Boss Rush";
    if (id == kQolTabRow) return "QoL";
    if (id == kPtclTabRow) return "Particles";
    if (id == kSaveFilesRow) return "Saves";
    if (id == kPatchNotesRow) return "Patch Notes";
    if (id == kModsTabRow) return "Mods";
    if (id == kMenuLayoutTabRow) return "Menu";
    if (id == kReportTabRow) return "Report";
    if (id == kHotkeysTabRow) return "Hotkeys";
    if (id == kOutfitsTabRow) return "Outfits";
    if (id >= kModTabFirst && id < kModTabFirst + kModTabMax) return ModTabTitle(id - kModTabFirst);
    const int pg = id - kPageRow;
    if (pg == pSettings) return "Presets";
    if (pg == pSCpu) return "CPU";
    if (pg == pSGpu) return "GPU";
    if (pg == pSGame) return "Game";
    if (pg == pFrameGen) return "Frame Gen";
    if (pg == pCamera) return "Camera";
    if (pg == pOvLook) return "Color Filter";
    if (pg == pOvHud) return "Game HUD";
    if (pg == pOvFrameMeter) return "Frame Meter";
    if (pg == pOvController) return "Controller";
    if (pg == pOvInput) return "Input Display";
    if (pg == pOvFps) return "FPS";
    if (pg == pDisplay) return "Display";
    return PageName(pg);
}

inline std::vector<std::pair<std::string, int>> g_packLastSub;
void ClearPackSubMemory() { g_packLastSub.clear(); }
static void RememberPackSub(const std::string& label, int dest) {
    for (auto& kv : g_packLastSub) {
        if (!_stricmp(kv.first.c_str(), label.c_str())) { kv.second = dest; return; }
    }
    g_packLastSub.push_back({label, dest});
}
static int RecallPackSub(const PackTab& pack) {
    for (const auto& kv : g_packLastSub) {
        if (!_stricmp(kv.first.c_str(), pack.label.c_str())) {
            for (int i = 0; i < pack.subCount; ++i)
                if (pack.subs[i] == kv.second) return kv.second;
        }
    }
    return pack.subCount > 0 ? pack.subs[0] : 0;
}

static int BuildDefaultPackTabs(PackTab* out, int cap) {
    int n = 0;
    auto pushPack = [&](const std::string& label) -> PackTab* {
        if (n >= cap) return nullptr;
        out[n] = PackTab{};
        out[n].label = label;
        return &out[n++];
    };
    auto addSub = [&](PackTab* p, int dest) {
        if (!p || p->subCount >= kMaxPackSubs) return;
        for (int i = 0; i < p->subCount; ++i) if (p->subs[i] == dest) return;
        p->subs[p->subCount++] = dest;
    };
    auto addRankModTabs = [&](PackTab* p, int rank) {
        for (int i = 0; i < modtabs::TabCount() && i < kModTabMax; ++i)
            if (modtabs::TabGroupRank(i) == rank && !ModTabSupersededByHosted(i)) addSub(p, kModTabFirst + i);
    };

    // 1. Core utility tabs first: Mods -> Menu -> Optimize -> Report (Report / Patch Notes)
    if (PackTab* p = pushPack("Mods")) addSub(p, kModsTabRow);
    if (PackTab* p = pushPack("Menu")) addSub(p, kMenuLayoutTabRow);
    if (PackTab* p = pushPack("Optimize")) {
        addSub(p, kPageRow + pSettings);
        addSub(p, kPageRow + pSCpu);
        addSub(p, kPageRow + pSGpu);
        addSub(p, kPageRow + pSGame);
        addSub(p, kPageRow + pFrameGen);
        addRankModTabs(p, 0);
    }
    if (PackTab* p = pushPack("Report/Notes")) {
        addSub(p, kReportTabRow);
        addSub(p, kPatchNotesRow);
    }
    if (PackTab* p = pushPack("Hotkeys")) addSub(p, kHotkeysTabRow);

    // 2. Modpack tabs in Mod Forge order: QoL & Visuals -> HUD & Meters -> Combat & Gameplay
    if (PackTab* p = pushPack("QoL & Visuals")) {
        addSub(p, kPageRow + pCamera);
        addRankModTabs(p, 1);  // e.g. Weather & Sky
        addSub(p, kPageRow + pOvLook);
        if (HideHudSettingRow() >= 0) addSub(p, kPageRow + pOvHud);
        addSub(p, kQolTabRow);
        addSub(p, kPtclTabRow);
    }
    if (PackTab* p = pushPack("Outfits")) addSub(p, kOutfitsTabRow);  // outfit mods Mod Forge turned on, worn live (menu/outfits.h)

    if (PackTab* p = pushPack("HUD & Meters")) {
        if (HostedModLoaded(kStyleRow)) addSub(p, kStyleRow);
        addRankModTabs(p, 2);  // e.g. DPS Meter (or StyleMeter fallback)
        addSub(p, kPageRow + pOvFrameMeter);
        addSub(p, kPageRow + pOvController);
        addSub(p, kPageRow + pOvInput);
        addSub(p, kPageRow + pOvFps);
    }

    {
        PackTab tmp{};
        tmp.label = "Combat & Gameplay";
        if (g_rematchSession.load()) {
            addSub(&tmp, kRematchRow);
            addSub(&tmp, kPracticeRow);
            addSub(&tmp, kPlayerRow);
        }
        if (HostedModLoaded(kSoulCoresRow)) addSub(&tmp, kSoulCoresRow);
        if (HostedModLoaded(kWeaponsRow)) addSub(&tmp, kWeaponsRow);
        addRankModTabs(&tmp, 3);
        if (tmp.subCount > 0 && n < cap) out[n++] = tmp;
    }
    // Boss Rush: fight a run of bosses back to back (Nioh3BossRematch hosts the page, like Boss Matches)
    if (g_rematchSession.load()) {
        if (PackTab* p = pushPack("Boss Rush")) addSub(p, kBossRushRow);
    }

    // 3. Custom Mod Packs & Standalone Installed Mods (rank >= 4)
    for (int i = 0; i < modtabs::TabCount() && i < kModTabMax; ++i) {
        if (modtabs::TabGroupRank(i) < 4 || ModTabSupersededByHosted(i)) continue;
        const char* grp = modtabs::TabGroupName(i);
        const bool isCustomPack = grp && grp[0] && _stricmp(grp, "Installed Mods") != 0;
        if (isCustomPack) {
            PackTab* existing = nullptr;
            for (int j = 0; j < n; ++j)
                if (!_stricmp(out[j].label.c_str(), grp)) { existing = &out[j]; break; }
            if (!existing) existing = pushPack(grp);
            addSub(existing, kModTabFirst + i);
        } else {
            if (PackTab* p = pushPack(TabShort(kModTabFirst + i))) addSub(p, kModTabFirst + i);
        }
    }

    // 4. Context-only Saves tab (title screen / pending save swap)
    if (savefiles::Pending() || savefiles::Allowed()) {
        if (PackTab* p = pushPack("Saves")) addSub(p, kSaveFilesRow);
    }
    return n;
}

static_assert(kTabOrderRowMax == kMaxPacks, "one Mod Menu order row per possible top tab");

// Top tabs in the player's order ([Menu] TabOrder), hidden ones ([Menu] TabHidden) left out unless keepHidden
// (the Mod Menu page lists them all so they can be shown again). menu/taborder.h has the rules.
static int ArrangePackTabs(PackTab* out, int cap, bool keepHidden) {
    PackTab def[kMaxPacks];
    const int n = BuildDefaultPackTabs(def, std::min(cap, kMaxPacks));
    std::string labels[kMaxPacks];
    for (int i = 0; i < n; ++i) labels[i] = def[i].label;
    int idx[kMaxPacks];
    const int k = taborder::Arrange(labels, n, g_cfg.tabOrder, g_cfg.tabHidden, keepHidden, idx);
    for (int i = 0; i < k; ++i) out[i] = def[idx[i]];
    return k;
}
int BuildPackTabs(PackTab* out, int cap) { return ArrangePackTabs(out, cap, false); }
int BuildAllPackTabs(PackTab* out, int cap) { return ArrangePackTabs(out, cap, true); }
int TopTabCount() {
    PackTab all[kMaxPacks];
    return BuildAllPackTabs(all, kMaxPacks);
}

// The active sub-tab / destination row ID for the currently displayed page.
int CurrentDest() {
    if (g_rematchPage) return g_hostTab;
    if (!g_pages.depth) return 0;
    const int pg = g_pages.page;
    if (pg == pModPage) return kModTabFirst + g_modTab;
    if (pg == pQolGeneral) return kQolTabRow;
    if (pg == pQolParticles) return kPtclTabRow;
    if (pg == pModsList) return kModsTabRow;
    if (pg == pMenuLayout) return kMenuLayoutTabRow;
    if (pg == pReportTab) return kReportTabRow;
    if (pg == pHotkeys) return kHotkeysTabRow;
    if (pg == pOutfits) return kOutfitsTabRow;
    if (pg == pPatchNotes || pg == pPatchRelease) return kPatchNotesRow;
    if (pg == pSaveFiles || pg == pSaveActions) return kSaveFilesRow;
    if (pg == pVrsTune) return kPageRow + pSGpu;
    if (pg == pDisplay) return kPageRow + pOvLook;
    return kPageRow + pg;
}
int CurrentTab() { return CurrentDest(); }

void ActivePackSub(const PackTab* packs, int n, int& packIdx, int& subIdx) {
    packIdx = 0; subIdx = 0;
    const int cur = CurrentDest();
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < packs[i].subCount; ++j) {
            if (packs[i].subs[j] == cur) { packIdx = i; subIdx = j; return; }
        }
    }
}
bool HasSubTabs() {
    PackTab packs[kMaxPacks];
    const int n = BuildPackTabs(packs, kMaxPacks);
    if (n <= 0) return false;
    int pi = 0, si = 0;
    ActivePackSub(packs, n, pi, si);
    return packs[pi].subCount > 1;
}

// Draws Row 1 (Main Pack Tabs) at (x, y) within `cols` columns; active pack is "[name]" in gold on soft gold wash.
// Flanked by [LB]/[RB] (L1/R1 on PlayStation, L/R on Nintendo) on controller, or [Q]/[E] on keyboard; clickable via mouse.
void DrawTabBar(float x, float y, int cols, float cw, float lineH, float sc, float a) {
    namespace ms = menu_style;
    PackTab packs[kMaxPacks];
    const int n = BuildPackTabs(packs, kMaxPacks);
    if (n <= 0) return;
    int ci = 0, si = 0;
    ActivePackSub(packs, n, ci, si);
    const bool keyMode = InputModality() == MOD_KEY;
    const bool showCaps = cols >= 18;
    const int capReserve = keyMode ? 3 : 4;  // [Q]/[E] = 2 cols + 1 gap; [LB]/[RB] = 3 cols + 1 gap (matches Row 2)
    const float innerX = showCaps ? x + (float)capReserve * cw : x;
    const int innerCols = showCaps ? cols - capReserve * 2 : cols;
    if (showCaps) {
        if (keyMode) {
            ms::Badge(x, y, "Q", 1, cw, sc, a);
            AddHit(kHitPackPrev, -1, x, y - sc, 2.f * cw, lineH);
            const float rx = x + (float)(cols - 2) * cw;
            ms::Badge(rx, y, "E", 1, cw, sc, a);
            AddHit(kHitPackNext, 1, rx, y - sc, 2.f * cw, lineH);
        } else {
            ms::Badge(x, y, "LB", 2, cw, sc, a);
            AddHit(kHitPackPrev, -1, x, y - sc, 3.f * cw, lineH);
            const float rx = x + (float)(cols - 3) * cw;
            ms::Badge(rx, y, "RB", 2, cw, sc, a);
            AddHit(kHitPackNext, 1, rx, y - sc, 3.f * cw, lineH);
        }
    }
    // Any number of tabs at any width: the strip scrolls with the current tab ("<3" / "5>" = tabs off each side),
    // and a label longer than the strip can hold (a custom pack name on an 800p handheld) is shortened with "..".
    constexpr int kMarkW = 3;
    const int maxLab = std::max(4, innerCols - 2 - 2 * kMarkW);
    int lens[kMaxPacks];
    for (int i = 0; i < n; ++i) lens[i] = std::min((int)packs[i].label.size(), maxLab);
    menu_nav::TabSeg seg[kMaxPacks];
    bool moreL = false, moreR = false;
    const int k = menu_nav::TabBar(lens, n, ci, innerCols, seg, moreL, moreR, kMarkW);
    if (moreL) {
        char m[8];
        snprintf(m, sizeof m, "<%d", std::min(seg[0].tab, 99));
        osd::DrawText(innerX, y, m, ms::Fade(cDim, a), sc);
        AddHit(kHitPackPrev, -1, innerX, y - sc, cw * 2.5f, lineH);
    }
    for (int i = 0; i < k; ++i) {
        const bool on = seg[i].tab == ci;
        char b[64];
        const std::string& full = packs[seg[i].tab].label;
        if ((int)full.size() > lens[seg[i].tab])
            snprintf(b, sizeof b, " %.*s.. ", std::max(0, lens[seg[i].tab] - 2), full.c_str());
        else
            snprintf(b, sizeof b, " %s ", full.c_str());
        const float sx = innerX + (float)seg[i].col * cw;
        const float sw = (float)seg[i].len * cw;
        const bool hov = AddHit(kHitPack, seg[i].tab, sx, y - sc, sw, lineH) && !on;
        const float r = std::fmax(2.f, std::floor(2.5f * sc + 0.5f));
        const float ul = sc < 1.5f ? 2.f : std::floor(1.5f * sc + 0.5f);
        if (on) {
            osd::DrawRoundRect(sx, y - sc, sw, lineH - sc, r, ms::Fade(0xD81F2224u, a));
            osd::DrawRect(sx + sc, y - sc + lineH - sc - ul, sw - 2.f * sc, ul, ms::Fade(ms::kAccent, a));
        } else if (hov) {
            osd::DrawRoundRect(sx, y - sc, sw, lineH - sc, r, ms::Fade(ms::kHoverBg, a));
        }
        osd::DrawText(sx, y, b, ms::Fade(on ? ms::kAccent : hov ? cWhite : cGray, a), sc);
    }
    if (moreR) {
        char m[8];
        const int right = std::min(n - 1 - seg[k - 1].tab, 99);
        snprintf(m, sizeof m, "%d>", right);
        const float mx = innerX + (float)(innerCols - (int)strlen(m)) * cw;
        osd::DrawText(mx, y, m, ms::Fade(cDim, a), sc);
        AddHit(kHitPackNext, 1, mx - cw * 0.5f, y - sc, cw * 2.5f, lineH);
    }
}

// Draws Row 2 (Sub-Tabs of the active pack) when the active pack has 2+ sub-tabs; active sub-tab in crisp cyan-gold wash.
// Flanked by [LT]/[RT] (L2/R2 on PlayStation, ZL/ZR on Nintendo) on controller, or [ / ] key caps on keyboard; clickable via mouse.
void DrawSubTabBar(float x, float y, int cols, float cw, float lineH, float sc, float a) {
    namespace ms = menu_style;
    PackTab packs[kMaxPacks];
    const int n = BuildPackTabs(packs, kMaxPacks);
    if (n <= 0) return;
    int pi = 0, si = 0;
    ActivePackSub(packs, n, pi, si);
    const PackTab& pk = packs[pi];
    if (pk.subCount <= 1) return;
    const bool keyMode = InputModality() == MOD_KEY;
    const bool showCaps = cols >= 18;
    const int capReserve = keyMode ? 3 : 4;  // key cap "[" is 2 cols + 1 gap; trigger cap "LT" is 3 cols + 1 gap
    const float innerX = showCaps ? x + (float)capReserve * cw : x;
    const int innerCols = showCaps ? cols - capReserve * 2 : cols;
    if (showCaps) {
        if (keyMode) {
            ms::Badge(x, y, "[", 1, cw, sc, a);
            AddHit(kHitSubPrev, -1, x, y - sc, 2.f * cw, lineH);
            const float rx = x + (float)(cols - 2) * cw;
            ms::Badge(rx, y, "]", 1, cw, sc, a);
            AddHit(kHitSubNext, 1, rx, y - sc, 2.f * cw, lineH);
        } else {
            ms::Badge(x, y, "LT", 2, cw, sc, a);
            AddHit(kHitSubPrev, -1, x, y - sc, 3.f * cw, lineH);
            const float rx = x + (float)(cols - 3) * cw;
            ms::Badge(rx, y, "RT", 2, cw, sc, a);
            AddHit(kHitSubNext, 1, rx, y - sc, 3.f * cw, lineH);
        }
    }
    int lens[kMaxPackSubs];
    for (int i = 0; i < pk.subCount; ++i) lens[i] = (int)strlen(TabShort(pk.subs[i]));
    menu_nav::TabSeg seg[kMaxPackSubs];
    bool moreL = false, moreR = false;
    const int k = menu_nav::TabBar(lens, pk.subCount, si, innerCols, seg, moreL, moreR);
    if (moreL) {
        osd::DrawText(innerX, y, "<", ms::Fade(cDim, a), sc);
        AddHit(kHitSubPrev, -1, innerX, y - sc, cw * 1.5f, lineH);
    }
    for (int i = 0; i < k; ++i) {
        const bool on = seg[i].tab == si;
        char b[64];
        snprintf(b, sizeof b, " %s ", TabShort(pk.subs[seg[i].tab]));
        const float sx = innerX + (float)seg[i].col * cw;
        const float sw = (float)seg[i].len * cw;
        const bool hov = AddHit(kHitSub, seg[i].tab, sx, y - sc, sw, lineH) && !on;
        const float r = std::fmax(2.f, std::floor(2.5f * sc + 0.5f));
        const float ul = sc < 2.f ? 1.f : std::floor(sc + 0.5f);
        if (on) {
            osd::DrawRect(sx + cw * 0.5f, y - sc + lineH - sc - ul, sw - cw, ul, ms::Fade(ms::kAccent, a));
        } else if (hov) {
            osd::DrawRoundRect(sx, y - sc, sw, lineH - sc, r, ms::Fade(ms::kHoverBg, a));
        }
        osd::DrawText(sx, y, b, ms::Fade(on ? cCyan : hov ? cWhite : cDim, a), sc);
    }
    if (moreR) {
        const float mx = innerX + (float)(innerCols - 1) * cw;
        osd::DrawText(mx, y, ">", ms::Fade(cDim, a), sc);
        AddHit(kHitSubNext, 1, mx - cw * 0.5f, y - sc, cw * 1.5f, lineH);
    }
}

// Opens any flat, private, manifest/community, or hosted destination directly without reload flash.
bool OpenTabDest(int next, const char* how) {
    if (next == CurrentDest()) return true;
    const bool hosted = IsHostedRow(next);
    if (hosted && g_rematchPage) {  // Hosted <-> Hosted: switch page in place
        rmb::Action openAct = rmb::OpenMenu, resumeAct = rmb::OpenMenu;
        HostedActions(next, openAct, resumeAct);
        const bool ok = PostRematchAction(resumeAct) || PostRematchAction(openAct);
        if (!ok) return false;
        for (auto& repeat : g_rep) repeat = 0;
        g_rematchOpened = false; g_hostTab = next; g_hostSwitchAt = Now();
        if (next == kRematchRow || next == kPracticeRow) g_modeSelection.Choose(next == kRematchRow ? 1 : 2, TrainingMode());
        MLOG("%s: %s", how, TabName(next));
        return true;
    }
    if (g_rematchPage) CloseRematchHostPage();
    g_pages.Reset();
    for (auto& repeat : g_rep) repeat = 0;
    g_sel = next;
    g_resumeHosted = true;  // returning to a hosted tab restores its page, row and filter
    Change(next, 0);
    g_resumeHosted = false;
    if (CurrentDest() != next) return false;
    MLOG("%s: %s", how, TabName(next));
    return true;
}

// LB / RB step across main Pack tabs, remembering each pack's active sub-tab during the session.
void SwitchTab(int dir) {
    PackTab packs[kMaxPacks];
    const int n = BuildPackTabs(packs, kMaxPacks);
    if (n <= 1) return;
    int curPack = 0, curSub = 0;
    ActivePackSub(packs, n, curPack, curSub);
    RememberPackSub(packs[curPack].label, CurrentDest());
    int pos = curPack;
    for (int step = 0; step < n - 1; ++step) {
        pos = menu_nav::Wrap(pos, dir, n);
        const PackTab& pk = packs[pos];
        const int want = RecallPackSub(pk);
        if (OpenTabDest(want, dir > 0 ? "tab RB" : "tab LB")) return;
        for (int j = 0; j < pk.subCount; ++j) {
            if (pk.subs[j] != want && OpenTabDest(pk.subs[j], dir > 0 ? "tab RB" : "tab LB")) return;
        }
    }
    EnterFirstTab();
}

// Menu open / Home: the first tab of the strip (Mods unless the player moved or hid it).
static void EnterFirstVisibleTab() {
    PackTab packs[kMaxPacks];
    const int n = BuildPackTabs(packs, kMaxPacks);
    const int cur = CurrentDest();
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < packs[i].subCount; ++j)
            if (packs[i].subs[j] == cur) return;  // already on the first openable tab
        for (int j = 0; j < packs[i].subCount; ++j)
            if (OpenTabDest(packs[i].subs[j], "first tab")) return;
    }
}

static bool RestoreSpot() {
    if (!g_cfg.rememberPos || !g_spot.valid || !g_spot.dest) return false;
    PackTab packs[kMaxPacks];
    const int n = BuildPackTabs(packs, kMaxPacks);
    bool shown = false;
    for (int i = 0; i < n && !shown; ++i)
        for (int j = 0; j < packs[i].subCount; ++j) shown |= packs[i].subs[j] == g_spot.dest;
    if (!shown) return false;  // that tab is not on the strip now
    g_pages.Reset();
    if (!OpenTabDest(g_spot.dest, "reopen")) return false;  // enters the tab the normal way (refreshes its data; hosted: resumes)
    if (g_spot.hosted) return g_rematchPage;
    {   // deeper pages of that tab (a selected save, a release's notes): only when the saved trail starts with this tab
        const auto& sp = g_spot.pages;
        bool same = sp.depth > g_pages.depth && sp.pages[g_pages.depth] == g_pages.page;
        for (int k = 0; same && k < g_pages.depth; ++k) same = sp.pages[k] == g_pages.pages[k];
        if (same) g_pages = sp;
    }
    int rows[kMenuRowCap];
    const int nr = PageRows(rows, true);
    for (int i = 0; i < nr; ++i)
        if (rows[i] == g_spot.sel) { g_sel = g_spot.sel; break; }
    if (CurrentDest() != g_spot.dest) return false;
    MLOG("reopened where it was closed: %s", TabName(g_spot.dest));
    return true;
}

// LT / RT (or [ / ] on keyboard) step across sub-tabs inside the active Pack tab.
void SwitchSubTab(int dir) {
    PackTab packs[kMaxPacks];
    const int n = BuildPackTabs(packs, kMaxPacks);
    if (n <= 0) return;
    int curPack = 0, curSub = 0;
    ActivePackSub(packs, n, curPack, curSub);
    const PackTab& pk = packs[curPack];
    if (pk.subCount <= 1) return;
    int pos = curSub;
    for (int step = 0; step < pk.subCount - 1; ++step) {
        pos = menu_nav::Wrap(pos, dir, pk.subCount);
        const int next = pk.subs[pos];
        if (OpenTabDest(next, dir > 0 ? "sub-tab RT" : "sub-tab LT")) {
            RememberPackSub(pk.label, next);
            return;
        }
    }
}

// Mouse direct click: jump directly to a main Pack tab (recalling its last active sub-tab).
void SwitchToPack(int targetPack) {
    PackTab packs[kMaxPacks];
    const int n = BuildPackTabs(packs, kMaxPacks);
    if (targetPack < 0 || targetPack >= n) return;
    int curPack = 0, curSub = 0;
    ActivePackSub(packs, n, curPack, curSub);
    if (targetPack == curPack) return;
    RememberPackSub(packs[curPack].label, CurrentDest());
    const PackTab& pk = packs[targetPack];
    const int want = RecallPackSub(pk);
    if (OpenTabDest(want, "tab click")) return;
    for (int j = 0; j < pk.subCount; ++j)
        if (pk.subs[j] != want && OpenTabDest(pk.subs[j], "tab click")) return;
}

// Mouse direct click: jump directly to a Sub-tab inside the active Pack tab.
void SwitchToSub(int targetSub) {
    PackTab packs[kMaxPacks];
    const int n = BuildPackTabs(packs, kMaxPacks);
    if (n <= 0) return;
    int curPack = 0, curSub = 0;
    ActivePackSub(packs, n, curPack, curSub);
    const PackTab& pk = packs[curPack];
    if (targetSub < 0 || targetSub >= pk.subCount || targetSub == curSub) return;
    const int next = pk.subs[targetSub];
    if (OpenTabDest(next, "sub-tab click")) RememberPackSub(pk.label, next);
}
