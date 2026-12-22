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
    look::Refresh("open");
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

// user #13529: the open shortcut (Start x3, Esc x3, the menu key) opens the CURRENT mode's page: Practice / Training session (or summoned
// bosses) -> the Practice page, a Boss Match (Fight now) -> the Boss Matches page, otherwise the first page. Mode from Training's
// ctx keys (shared/session_ctx.h: session.mode 1 Boss Match / 2 Practice, training.active bit 2 = summoned bosses alive, fresh
// training.beat; 2.0.28 layers audit: no Training export). B on that page returns to the first page.
int TrainingMode() {
    int mode = -1, active = -1;
    N3SessRead(CoreCtxGet(N3CTX_TR_BEAT), CoreCtxGet(N3CTX_SESSION_MODE), CoreCtxGet(N3CTX_TR_ACTIVE), GetTickCount64(), &mode, &active);
    return N3SessMenuMode(mode, active);
}
menu_mode::Selection g_modeSelection;
int g_hostTab = 0;  // #44232: hosted tab row id on screen (valid while g_rematchPage)
ULONGLONG g_hostSwitchAt = 0;  // tick of latest hosted tab entry/switch so Waiting avoids 1-frame flash
bool OpenHostedTab(int id, bool resume);
void OpenModePage(bool ready) {
    if (!ready) return;
    const int m = g_modeSelection.Reopen(TrainingMode());
    if (m != 1 && m != 2) return;
    const int tab = m == 1 ? kRematchRow : kPracticeRow;
    if (HostedModLoaded(tab) && OpenHostedTab(tab, false)) {
        for (auto& repeat : g_rep) repeat = 0;
        MLOG("opened on the %s page (current mode, #13529)", m == 1 ? "Boss Matches" : "Practice");
    }
}

void CloseCover(const char* why) {
    g_coverTombstone=g_coverToken.load();g_coverTombstoneSession=g_coverSession.load();
    CloseRematchHostPage();
    for(PadSlot& p:g_pad)p.latch=false;
    g_keyLatch=0;g_pressed=0;g_toggleReq=0;for(auto& repeat:g_rep)repeat=0;g_open=0;g_coverEnabled=false;g_coverToken=0;g_coverPresented=0;
    snprintf(g_coverNotice,sizeof(g_coverNotice),"%s",why);g_coverNoticeUntil=Now()+8000;g_coverNoticeColor=0;
    MLOG("transition cover closed: %s (native ownership unchanged)",why);
}
void Back() {
    if (!g_cfg.layout && g_pages.depth <= 1) { Close("B / Esc"); for (auto& repeat : g_rep) repeat = 0; return; }
    if (!g_pages.Back(g_sel)) Close("B / Esc");
    for (auto& repeat : g_rep) repeat = 0;
}

bool RemoteValue(int id, int& value);
void SyncConfigFromLive(int id) {
    std::string value;
    int number = 0;
    auto& o = osd::Overlay();
    if (id == kPos) value = osd::PositionName(o.pos);
    else if (id == kScale) value = std::to_string(o.scale);
    else if (id == kOffX || id == kOffY) value = std::to_string(id == kOffX ? o.offX : o.offY);
    else if (secs::PlaceOf(id)) value = Available(id) ? secs::AtPlace(id)->raw : "";
    else if (Available(id) && RemoteValue(id, number)) value = std::to_string(number);
    for (int i = 0; i < kConfigN; ++i) {
        if (kConfigSettings[i].legacy != id) continue;
        auto& preference = g_configValues.values[(size_t)i];
        preference.changed = false;
        if (!value.empty()) preference.text = value;
    }
}
// A section's row was changed: unsaved edits count like the menu's own (saved when the menu closes), and a second row for the
// same key follows. host = the menu's row it stands for, -1 = none.
void AfterSection(int host) {
    if (secs::SaveNow() == N3SEC_SAVE_UNSAVED) g_dirty = true;
    if (secs::PlaceOf(host)) SyncConfigFromLive(host);
}
// A place's row to a value (a second row for the same key, 'menu set').
bool SetPlace(int id, const char* raw) {
    const bool ok = secs::Set(secs::MapId(id, false), raw);
    AfterSection(id);
    return ok;
}
char g_configReply[256] = "";
int g_configReplyRow = -1;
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
                const std::string want = v;
                SetPlace(kHitStop, want.c_str());
                snprintf(g_configReply, sizeof(g_configReply), atoi(want.c_str()) ? "Hit slow-mo fix on now. Save to keep it." : "Hit slow-mo fix off now. Save to keep it.");
            } else
                snprintf(g_configReply, sizeof(g_configReply), "Hit-stop patch (P11) is not installed this session; save for the next launch.");
        } else if (!strcmp(d.key, "FrameWarp")) {
            const std::string want = v;
            SetPlace(kFrameWarp, want.c_str());
            snprintf(g_configReply, sizeof(g_configReply), atoi(want.c_str()) ? "Frame warp on now (auto-supports FSR Frame Gen). Save to keep it." : "Frame warp off now. Save to keep it.");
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

// Camera Customization: CamKi's own page now ("page.CamKi", kCamKiTabRow; 2.0.28 audit #6). EngineFix keeps no camera code.
#include "../../../shared/n3modules.h"  // N3ModW: .dll first, then the root .asi (TASK #195988)

#include "../menu_defaults_impl.h"

bool IsHostedRow(int id) {
    // 2.0.28 (user): Style Meter and Extra Weapons are never hosted; their settings live only in their own manifest tab
    return id == kRematchRow || id == kPracticeRow || id == kPlayerRow || id == kSoulCoresRow || id == kBossRushRow || id == kFrameMeterTabRow ||
           id == kColorFiltersTabRow || id == kCamKiTabRow || id == kCarnageRow || id == kOutfitsTabRow || id == kOutfitBodyTabRow || id == kSavesTabRow;
}
// A provider that was just attached may not have published its first snapshot yet: its open is kept for 1.5 s (present.h posts it).
uint32_t g_hostPendingAct = 0;
ULONGLONG g_hostPendingUntil = 0;
void PendHostOpen(uint32_t act) { g_hostPendingAct = act; g_hostPendingUntil = Now() + 1500; }
// Open / resume the active host's page. A mod that is busy this very moment is asked again next frame: the player's tab press is not
// lost, and a page that should come back where it was is not opened anew instead. false = the mod refused it.
bool PostHostOpen(uint32_t act) {
    g_hostPendingAct = 0;
    g_rematchPostResult = rmb::Accepted;
    if (PostRematchAction(act)) return true;
    if (g_rematchPostResult == rmb::Busy || g_rematchPostResult == rmb::StaleGeneration) { PendHostOpen(act); return true; }
    return act == N3PG_RESUME && PostHostOpen(N3PG_OPEN);
}
// Opens manifest tab tab's own page (its mod's Page Provider) as a hosted page inside that tab.
bool OpenModTabPage(int tab) {
    if (!ModTabProvider(tab) || !ActivateHost(pageroute::kSlots + tab)) return false;
    if (!RefreshRematchHost(Now())) PendHostOpen(N3PG_OPEN);
    else if (!PostHostOpen(N3PG_OPEN)) return false;
    g_rematchPage = true; g_rematchOpened = false; g_hostTab = kModTabFirst + tab; g_hostSwitchAt = Now();
    for (auto& repeat : g_rep) repeat = 0;
    return true;
}
// Opens hosted tab id on the host that owns it now. true = the page is (being) opened.
bool OpenHostedTab(int id, bool resume) {
    const int slot = HostedSlot(id);
    if (slot < 0 || !ActivateHost(slot)) return false;
    const uint32_t act = resume ? N3PG_RESUME : N3PG_OPEN;
    if (!RefreshRematchHost(Now())) PendHostOpen(act);
    else if (!PostHostOpen(act)) return false;
    g_rematchPage = true; g_rematchOpened = false; g_hostTab = id; g_hostSwitchAt = Now();
    return true;
}
// dir: -1 left, +1 right, 0 = A / Enter
bool g_resumeHosted = false;  // #79226: set by SwitchTab while it opens a hosted tab
void Change(int id, int dir) {
    if (secs::PlaceOf(id)) id = secs::MapId(id, false);
    if (secs::Change(id, dir)) {  // a page section's row: its owner applies and saves it in its own ini (by key)
        AfterSection(secs::HostId(id));
        return;
    }
    if (id < 0) return;
    if (look::Change(id, dir)) return;  // Menu look, Mods page groups
    if (id == kResetPageRow) { if (!dir) ResetCurrentPage(); return; }
    if (IsHostedRow(id)) {
        if (dir == 0 && OpenHostedTab(id, g_resumeHosted)) {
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
    if (id == kModPageRow) {  // the manifest tab's own page, drawn by its mod (Page Provider); B at its first page comes back here
        if (dir == 0 && !OpenModTabPage(g_modTab)) snprintf(modtabs::g_note, sizeof modtabs::g_note, "That page is not ready yet: try again.");
        return;
    }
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
        const look::Place p = look::HeightPlace();
        *p.v = dir == 0 ? p.def : std::clamp(*p.v + (dir > 0 ? 4 : -4), p.lo, p.hi);
        g_dirty = true;
        MLOG("Menu layout: height -> %d%%", *p.v);
        return;
    }
    if (id == kMenuPosXRow) {
        g_cfg.panelPosX = dir == 0 ? 0 : std::clamp(g_cfg.panelPosX + (dir > 0 ? 5 : -5), -100, 100);
        g_dirty = true;
        MLOG("Menu layout: offset X -> %d%%", g_cfg.panelPosX);
        return;
    }
    if (id == kMenuPosYRow) {
        const look::Place p = look::PosYPlace();
        *p.v = dir == 0 ? p.def : std::clamp(*p.v + (dir > 0 ? 5 : -5), p.lo, p.hi);
        g_dirty = true;
        MLOG("Menu layout: offset Y -> %d%%", *p.v);
        return;
    }
    if (id == kMenuResetRow) {
        if (dir == 0) {
            g_cfg.panelCols = 84;
            g_cfg.panelDock = 0;
            g_cfg.panelPosX = 0;
            g_cfg.panelPosY = 0;
            g_cfg.panelHeightPct = 66;
            g_cfg.lookHeightPct = 88;
            g_cfg.lookPosY = 50;
            g_cfg.scale = 0.f;
            for (int i = 0; i < kConfigN; ++i)
                if (!strcmp(kConfigSettings[i].section, "Menu") && !strcmp(kConfigSettings[i].key, "Scale")) {
                    g_configValues.values[(size_t)i].text = "0";
                    g_configValues.values[(size_t)i].changed = true;
                }
            g_dirty = true;
            MLOG("Menu layout: reset to defaults (Right, 84 cols, %d%% height, auto text size)", look::HeightPlace().def);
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
    if (id == kShareDataRow) {  // A flips, Right = ON, Left = OFF
        const bool on = dir > 0 ? true : dir < 0 ? false : !reports::ShareData();
        if (on != reports::ShareData()) reports::SetShareData(on);
        MLOG("Share data row -> %d", on ? 1 : 0);
        return;
    }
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
    switch (id) {
        case kFps: o.fpsCounter = !o.fpsCounter; break;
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
bool IsTabRow(int id) { return IsHostedRow(id) || id == kPatchNotesRow || (id >= kPageRow && id < kBackRow) ||
                               id == kModsTabRow || id == kMenuLayoutTabRow || id == kReportTabRow || id == kHotkeysTabRow || id == kQolTabRow || id == kPtclTabRow ||
                               (id >= kModTabFirst && id < kModTabFirst + kModTabMax); }
int TabRows(int* out) {
    const int page = g_pages.page;
    g_pages.page = pRoot;  // PageRows describes the current page; borrow the first page's list (Present thread only)
    int rows[kMenuRowCap];
    const int n = PageRows(rows, true);
    g_pages.page = page;
    int k = 0;
    for (int i = 0; i < n; ++i)
        if (IsTabRow(rows[i])) out[k++] = rows[i];
    return k;
}
const char* TabName(int id) {
    if (id == kModsTabRow) return "Mods";  // TASK #197309
    if (id == kMenuLayoutTabRow) return "Mod Menu";
    if (id == kReportTabRow) return "Report & Support";
    if (id == kHotkeysTabRow) return "Active Hotkeys";
    if (id == kOutfitsTabRow) return "Outfits";
    if (id == kOutfitBodyTabRow) return "Outfit Body";
    if (id == kQolTabRow) return "QoL Settings";
    if (id == kPtclTabRow) return "Particles";
    if (id == kSoulCoresRow) return "Soul Cores";
    if (id == kSavesTabRow) return "Saves";
    if (id == kCarnageRow) return "Carnage Select";
    if (id == kBossRushRow) return "Boss Rush";
    if (id == kFrameMeterTabRow) return "Frame Meter";
    if (id == kColorFiltersTabRow) return "Color Filter";
    if (id == kCamKiTabRow) return "Camera Customization";  // 2.0.28 audit #6: the title EngineFix's own Camera page had
    if (id >= kModTabFirst && id < kModTabFirst + kModTabMax) return ModTabTitle(id - kModTabFirst);
    return id == kPatchNotesRow ? "Patch notes" : id == kRematchRow ? "Boss Matches" : id == kPracticeRow ? "Training" : id == kPlayerRow ? "Player" : PageName(id - kPageRow);
}
// Short label for sub-tabs and standalone 1-sub pack tabs
const char* TabShort(int id) {
    if (!id) return "Presets";
    if (id == kRematchRow) return "Boss Matches";
    if (id == kPlayerRow) return "Player";
    if (id == kPracticeRow) return "Training";
    if (id == kSoulCoresRow) return "Soul Cores";
    if (id == kSavesTabRow) return "Saves";
    if (id == kCarnageRow) return "Carnage Select";
    if (id == kBossRushRow) return "Boss Rush";
    if (id == kFrameMeterTabRow) return "Frame Meter";
    if (id == kColorFiltersTabRow) return "Color Filter";
    if (id == kCamKiTabRow) return "Camera";
    if (id == kQolTabRow) return "QoL";
    if (id == kPtclTabRow) return "Particles";
    if (id == kPatchNotesRow) return "Patch Notes";
    if (id == kModsTabRow) return "Mods";
    if (id == kMenuLayoutTabRow) return "Menu";
    if (id == kReportTabRow) return "Report";
    if (id == kHotkeysTabRow) return "Hotkeys";
    if (id == kOutfitsTabRow) return "Outfits";
    if (id == kOutfitBodyTabRow) return "Body";
    if (id >= kModTabFirst && id < kModTabFirst + kModTabMax) return ModTabTitle(id - kModTabFirst);
    const int pg = id - kPageRow;
    if (pg == pSettings) return "Presets";
    if (pg == pSCpu) return "CPU";
    if (pg == pSGpu) return "GPU";
    if (pg == pSGame) return "Game";
    if (pg == pFrameGen) return "Frame Gen";
    if (pg == pOvLook) return "Color Filter";
    if (pg == pOvHud) return "Game HUD";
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

// Pack off = its top tab gone. QoL & Visuals and HUD & Meters also hold Engine Fix's own [Feature]s (Engine Fix manifest.ini), which
// Mod Forge's pack switch turns off with the mods: such a pack is on while one of its mods or features is on. It also stays while
// the player is on one of its Engine Fix pages, so switching the last feature off there does not pull the page away.
static bool CfgOn(const char* key) {
    for (int i = 0; i < kConfigN; ++i)
        if (!strcmp(kConfigSettings[i].section, "Menu") && !strcmp(kConfigSettings[i].key, key))
            return atoi(g_configValues.values[(size_t)i].text.c_str()) != 0;
    return false;
}
static bool RankModOn(int rank) {
    for (int i = 0; i < modtabs::TabCount() && i < kModTabMax; ++i)
        if (modtabs::TabGroupRank(i) == rank && ModTabOn(i)) return true;
    return false;
}
static bool SkipLoadPromptOn() {  // the Skip Load Prompt mod's row, as the last page build read it
    const N3SectionRowV3* r = secs::DataOf(secs::MapId(kAutoCont, false));
    return r && !strcmp(r->raw, "1");
}
static bool QolPackOn() {
    const int d = CurrentDest();
    return HostedModLoaded(kCamKiTabRow) || HostedModLoaded(kColorFiltersTabRow) || RankModOn(1) || CfgOn("GameMenuRepeat") ||
           CfgOn("HideOverlaysInGameMenus") || CfgOn("HideGameHud") || SkipLoadPromptOn() ||
           (secs::AtPlace(kEp7) && atoi(secs::AtPlace(kEp7)->raw) > 0) || d == kQolTabRow || d == kPtclTabRow || d == kPageRow + pOvHud;
}
static bool HudPackOn() {
    const int d = CurrentDest();
    return HostedModLoaded(kFrameMeterTabRow) || RankModOn(2) || CfgOn("ControllerDisplay") || CfgOn("InputDisplay") ||
           d == kPageRow + pOvController || d == kPageRow + pOvInput;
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
            if (modtabs::TabGroupRank(i) == rank && ModTabOn(i)) addSub(p, kModTabFirst + i);
    };

    const bool qolOn = QolPackOn(), hudOn = HudPackOn();
    // 1. Core utility tabs first: Mods -> Menu -> Optimize -> Report (Report / Patch Notes)
    if (PackTab* p = pushPack("Mods")) addSub(p, kModsTabRow);
    if (PackTab* p = pushPack("Menu")) addSub(p, kMenuLayoutTabRow);
    if (PackTab* p = pushPack("Optimize")) {
        addSub(p, kPageRow + pSettings);
        addSub(p, kPageRow + pSCpu);
        addSub(p, kPageRow + pSGpu);
        addSub(p, kPageRow + pSGame);
        addSub(p, kPageRow + pFrameGen);
        if (!hudOn) addSub(p, kPageRow + pOvFps);  // the FPS counter is Engine Fix's, not a pack feature: never lost with the pack
        addRankModTabs(p, 0);
    }
    if (PackTab* p = pushPack("Report/Notes")) {
        addSub(p, kReportTabRow);
        addSub(p, kPatchNotesRow);
    }
    if (PackTab* p = pushPack("Hotkeys")) addSub(p, kHotkeysTabRow);

    // 2. Modpack tabs in Mod Forge order: QoL & Visuals -> HUD & Meters -> Combat & Gameplay
    if (PackTab* p = qolOn ? pushPack("QoL & Visuals") : nullptr) {
        if (HostedModLoaded(kCamKiTabRow)) addSub(p, kCamKiTabRow);  // CamKi's own page (page.CamKi), same place (audit #6)
        addRankModTabs(p, 1);  // e.g. Weather & Sky
        if (HostedModLoaded(kColorFiltersTabRow)) addSub(p, kColorFiltersTabRow);  // Nioh3ColorFilters' own page (page.ColorFilters)
        if (HideHudSettingRow() >= 0) addSub(p, kPageRow + pOvHud);
        addSub(p, kQolTabRow);
        addSub(p, kPtclTabRow);
    }
    if (HostedModLoaded(kOutfitsTabRow) || HostedModLoaded(kOutfitBodyTabRow)) {  // Nioh3Outfits' own pages (page.Outfits, page.Outfits.Body)
        PackTab* p = pushPack("Outfits");
        for (int id : {kOutfitsTabRow, kOutfitBodyTabRow}) if (p && HostedModLoaded(id)) addSub(p, id);
    }

    if (PackTab* p = hudOn ? pushPack("HUD & Meters") : nullptr) {
        addRankModTabs(p, 2);  // Style Meter, DPS Meter: always their own manifest tabs (2.0.28)
        if (HostedModLoaded(kFrameMeterTabRow)) addSub(p, kFrameMeterTabRow);  // Nioh3FrameMeter's own page (page.FrameMeter)
        addSub(p, kPageRow + pOvController);
        addSub(p, kPageRow + pOvInput);
        addSub(p, kPageRow + pOvFps);
    }

    {
        PackTab tmp{};
        tmp.label = "Combat & Gameplay";
        for (int id : {kRematchRow, kPracticeRow, kPlayerRow, kSoulCoresRow, kCarnageRow})  // page_route_calc.h: each mod's own provider (Boss Matches: or BR's bridge)
            if (HostedModLoaded(id)) addSub(&tmp, id);
        addRankModTabs(&tmp, 3);
        if (tmp.subCount > 0 && n < cap) out[n++] = tmp;
    }
    // Boss Rush: fight a run of bosses back to back (Nioh3BossRematch hosts the page, like Boss Matches)
    if (HostedModLoaded(kBossRushRow)) {
        if (PackTab* p = pushPack("Boss Rush")) addSub(p, kBossRushRow);
    }

    // 3. Custom Mod Packs & Standalone Installed Mods (rank >= 4)
    for (int i = 0; i < modtabs::TabCount() && i < kModTabMax; ++i) {
        if (modtabs::TabGroupRank(i) < 4 || !ModTabOn(i)) continue;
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

    // 4. Context-only Saves tab: the Saves mod's page, only while that mod says so (title screen / pending save swap)
    if (HostedModLoaded(kSavesTabRow))
        if (PackTab* p = pushPack("Saves")) addSub(p, kSavesTabRow);
    return n;
}

static_assert(kTabOrderRowMax == kMaxPacks, "one Mod Menu order row per possible top tab");

// Top tabs in the player's order ([Menu] TabOrder), hidden ones ([Menu] TabHidden) left out unless keepHidden
// (the Mod Menu page lists them all so they can be shown again). menu/taborder.h has the rules.
static int ArrangePackTabs(PackTab* out, int cap, bool keepHidden) {
    PackTab def[kMaxPacks];
    const int n = BuildDefaultPackTabs(def, std::min(cap, kMaxPacks));
    if (look::Active())  // the sidebar's own default order
        std::stable_sort(def, def + n, [](const PackTab& a, const PackTab& b) { return lookview::SideRank(a.label) < lookview::SideRank(b.label); });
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
    if (pg == pPatchNotes || pg == pPatchRelease) return kPatchNotesRow;
    if (pg == pDisplay) return HostedModLoaded(kColorFiltersTabRow) ? kColorFiltersTabRow : HostedModLoaded(kCamKiTabRow) ? kCamKiTabRow : kPageRow + pg;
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
    if (hosted && g_rematchPage && HostedSlot(next) >= 0 && HostedSlot(next) == g_activeHost && HostedModLoaded(next)) {  // that host is already drawing: in place
        const bool ok = PostRematchAction(N3PG_RESUME) || PostRematchAction(N3PG_OPEN);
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
    // returning to a hosted tab restores its page, row and filter; Saves starts on its first row, only a reopened menu keeps the row
    g_resumeHosted = next != kSavesTabRow || !strcmp(how, "reopen");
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
