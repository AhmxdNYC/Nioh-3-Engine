// menu.cpp - in-game mod menu of Nioh3EngineFix (see menu.h and notes\osd-design.md section 10).
//
// Input
//   * Controller: the game reads its pads through XInputGetState in its import table (XINPUT1_4 ordinal 2, IAT slot
//     0x38E2C50 on v2.02, called by the [App]InputUpdateWorker thread every logic frame - notes\input-thread.md).
//     We swap that IAT slot for HkXInputGetState, which calls the previous pointer (so the Steam overlay's inline hook
//     inside xinput stays in the chain), records button edges for the menu and detects the open gesture (default:
//     hold Start 5 s). While the menu is open, and afterwards until every button is released, the game gets a neutral
//     pad. A short Start press reaches the game untouched.
//   * Keyboard: the game reads it with IDirectInputDevice8::GetDeviceState(256). We patch slot 9 of the shared
//     DirectInput device vtables (A and W) of the system dinput8.dll: the menu key (default F10) is always hidden from
//     the game, the navigation keys only while the menu is open (and until released after closing). The W3 message
//     hook additionally drops WM_KEYDOWN/WM_SYSKEYDOWN of the menu key, so Windows never enters the F10 menu mode.
//   * Fallback: whatever could not be hooked is polled from the Present hook (xinput1_4 / 1_3 / 9_1_0 loaded
//     dynamically, GetAsyncKeyState); the game then also sees the presses (logged).
// Drawing and every state change run on the Present-hook thread (osd.cpp calls OnPresent + Draw under its lock).

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#define N3_CONTROLLER_FEATURES_OWNER  // EngineFix owns [General] ControllerFeatures (audit #10)
#include "../../controller_features.h"
#include "patch_defaults.h"
#include "../../shared/gamerva.h"
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <xinput.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../perf/extraperf.h"
#include "../../perf/gpuopt.h"
#include "../../perf/vrs_menu.h"
#include "../../perf/extraperf_menu.h"
#include "../../input/inputlog.h"
#include "menu.h"
#include "menu_mode.h"
#include "updatecheck.h"
#include "../../loading/savefiles.h"
#include "../../crash_guards/titlegate.h"  // overlay prompt: idle title screen (read-only gate)
#include "overlayprompt_calc.h"
#include "../../settings/store.h"
#include "../../menu_navigation.h"
#include "../../overlay/osd.h"
#include "../../crash_guards/crashreport.h"
#include "../../crash_guards/reportsend.h"
#include "../../crash_guards/crashupload.h"
#include "menu_style.h"
#include "help_wrap.h"
#include "../../input/menurepeat.h"
#include "../../input/pad_family.h"
#include "../../overlay/padcard.h"
#include "btnstyle_migrate.h"
#include "../../overlay/padviz.h"
static_assert(padcard::kDeadL == XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE && padcard::kDeadR == XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE,
              "padcard drift deadzones must match XInput");  // #106253
#include "../../overlay/paddebug.h"
#include "../../overlay/inputhist.h"
#include "../../overlay/hudhide.h"
#include "../../rematch_menu_bridge.h"
#include "../../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off
#include "../../perf/psoswap.h"    // #194017 [Look] color filter
#include "../../perf/fwarp.h"
#include "menu/coremod.h"  // Core API v2 module finder (TASK #197037). Global, so the menu headers can call it.
#include "../../shared/session_ctx.h"  // Training / Soul Cores state as Core ctx keys (2.0.28 layers audit: no mod exports)
#include "menu/menu_action_slot.h"  // the accepted action Training logs on Fight now (menustate take_action)
#include "../../shared/abi/n3svc.h"
#include "../../shared/abi/pages_abi.h"  // Page Provider service: one tab per provider (menu_rematch_host.h)
#include "menu/page_route_calc.h"
namespace toolsvc { void Start(); }  // tool_services.h, included at the end

namespace menu {
namespace {
using LogFn = void (*)(const char*, ...);
LogFn g_log = nullptr;
#include "menu_rematch_host.h"

#define MLOG(...)                               \
    do {                                        \
        if (g_log) g_log("MENU: " __VA_ARGS__); \
    } while (0)

#include "menu/engine_stopflags.h"
#include "menu/pause_reason_calc.h"  // GH #297: GamePauseReason order
#include "menu/ripsig.h"  // GH #331

#include "menu/config.h"
#include "menu/taborder.h"

#include "menu/input_state.h"

#include "menu/pad_feed.h"

#include "menu/key_feed.h"

#include "menu/hooks.h"

#include "menu/freeze.h"

#include "menu/items.h"

#include "menu/save.h"

#include "menu/glyphs.h"

#include "menu/actions.h"

#include "menu/remote.h"

#include "menu/shrine_reload.h"

#include "menu/present.h"

#include "menu/draw.h"

#include "menu/overlayprompt.h"  // first-launch "keep the top-right shortcuts?" popup + [Menu] OverlayKey

}  // namespace

// HV log (#165609): the connected HID joysticks / gamepads, for the Worker's haptics stats line (same list as UO #10 / #8).
int ConnectedPads(uint16_t* vid, uint16_t* pid, int cap) {
    padcard::PadId pads[16];
    const int n = EnumPads(pads, std::min(cap, 16));
    for (int i = 0; i < n; ++i) { vid[i] = pads[i].vid; pid[i] = pads[i].pid; }
    return n;
}

// Menu panel scale. The FPS counter uses osd::CounterScale ([Overlay] Scale), not this.
float PanelScale(unsigned W, unsigned H) {
    const int cols = std::clamp(g_cfg.panelCols, 58, 104);
    const float maxByW = ((float)W * 0.92f - 24.f) / ((float)(cols + 4) * osd::kGlyphW);
    return std::max(0.5f, std::min(AutoScale(H) * 0.75f, maxByW));
}

// #anybuild: the menu's own game-address check (g_anyb, menu/config.h). Configure runs after gamerva::Verify (dllmain), so a
// lookup on another build resolves its pattern on decrypted code. One flag per feature; a failed check turns only that feature
// off with a log line (and a skipped-features line). The source files named here are checked by tests/test_anybuild_sites.py:
// their rvas.json addresses are unique on 3.00.02 and 3.00.01 with displacement-only wildcards.
static const char* const kAnyBuildMenuFreeze[] = {"freeze.h", nullptr};           // the frame manager G (stop-request counter)
static const char* const kAnyBuildMenuPause[] = {"present.h", nullptr};           // G stop flags, menu / control-off / input-block code
static const char* const kAnyBuildMenuPrompt[] = {"titlegate.h", "titlegate_core.h", nullptr};  // the game's mode stack
static const char* const kAnyBuildMenuXInput[] = {"hooks.h", nullptr};            // XInputGetState IAT slot
void AnyBuildCheck(bool known, bool haveBase) {
    struct One { bool* flag; const char* const* files; const char* what; const char* iniKey; };
    const One all[] = {
        {&g_anyb.engineSlots, osd::kAnyBuildOsd, "frame generation / upscaler rows", nullptr},
        {&g_anyb.freeze, kAnyBuildMenuFreeze, "menu freeze (game paused while the menu is open)", "FreezeGame"},
        {&g_anyb.pause, kAnyBuildMenuPause, "game pause / menu detection (pause hint, outfit signals)", "PauseHint"},
        {&g_anyb.prompt, kAnyBuildMenuPrompt, "overlay prompt title / loading signal", nullptr},
        {&g_anyb.xinputIat, kAnyBuildMenuXInput, "XInputGetState slot fallback", nullptr},
    };
    for (const One& o : all) {
        uint32_t miss = 0;
        int nMiss = 0;
        *o.flag = haveBase && gamerva::SitesOk(known, o.files, &miss, &nMiss);
        if (known || !haveBase) continue;
        if (*o.flag) {
            MLOG("other game build - %s: game addresses found by pattern", o.what);
        } else {
            MLOG("%s off on this game build - %s", o.what, gamerva::SitesWhy(known, miss, nMiss));
            if (o.iniKey) PSkip_UnknownBuild("EngineFix", o.what, o.iniKey);
        }
    }
}

// ---- public ------------------------------------------------------------------------------------------------------------------
void Configure(const Host& h) {
    g_host = h;
    g_log = h.log;
    g_ini = h.iniPath ? h.iniPath : L"";
    // #anybuild: h.knownBuild is only the "exact 3.00.02" hint; savefiles::Configure runs gamerva::SitesOk on it (any DLC2 exe
    // whose title-gate addresses are found by pattern is on, tests/savefiles_harness.cpp), then byte-checks the top-mode site.
    savefiles::Configure(h.base,h.knownBuild,g_ini.c_str(),h.log);
    g_host.iniPath = nullptr;  // not kept (g_ini owns the copy)
    {
        vrsmenu::Values v;
        v.mode = (int)GetPrivateProfileIntW(L"Perf", L"VrsCeiling", 0, g_ini.c_str());
        v.layouts = (int)GetPrivateProfileIntW(L"Perf", L"VrsLayouts", 7, g_ini.c_str());
        v.rate = (int)GetPrivateProfileIntW(L"Perf", L"VrsRate", 0, g_ini.c_str());
        v.skip = GetPrivateProfileIntW(L"Perf", L"VrsSkipSkinned", 1, g_ini.c_str()) != 0;
        v.keep = GetPrivateProfileIntW(L"Perf", L"VrsKeepCharacters", 1, g_ini.c_str()) != 0;
        v.wide = (int)GetPrivateProfileIntW(L"Perf", L"VrsWideExclude", 0, g_ini.c_str());
        // #150301/#897: Handheld presets (6/7/8) turn World shading (VRS 70) on at boot (gpuopt.cpp); show and save the same state
        const bool fromPreset = v.mode == 0 &&
            extraperf::PresetWantsWorldShading((int)GetPrivateProfileIntW(L"ExtraPerf", L"Preset", 0, g_ini.c_str()));
        if (fromPreset) { v = vrsmenu::Values{}; v.mode = 1; v.wide = extraperf::kHandheldVrsWide; }
        g_vrsVals = vrsmenu::Clamped(v);
        g_vrsEdited = fromPreset;  // a menu save writes Preset = 0 + explicit keys, so World shading must be written too
        g_vrsPresetOn = false;  // #150469: SaveValues (not the glitter-guard On switch) so the every-draw mask is saved
    }
    g_bootVrs = g_vrsVals.mode != 0;
    g_selectedEpPreset = -1;
    g_bootWorkerCap = h.workerCap;
    g_bootP12 = h.p12;
    g_bootL1Wine = h.l1OnWine;
    g_bootFgWine = h.fgOnWine;
    g_bootFwp = h.fwp;
    g_bootFgQueue = h.fgQueue;
    for (int e = 0; e < kNumExp; ++e) g_expIni[e] = h.exp[e].enable ? (*h.exp[e].enable ? 1 : 0) : h.exp[e].ini;
    for (int e = 0; e < kNumExp; ++e) {
        g_expIni0[e] = g_expIni[e];
        g_expAuto[e] = patchdef::PatchIniInt(kExpIniKey[e], 0, g_ini.c_str()) < 0;
    }
    g_r1Auto = (int)patchdef::PatchIniInt(L"R1", 0, g_ini.c_str()) < 0;
    g_r1AutoOn = h.r1Timeout && *h.r1Timeout ? 1 : 0;
    g_l1WineAuto = (int)patchdef::PatchIniInt(L"L1OnWine", 0, g_ini.c_str()) < 0;
    g_l1WineAutoVal = h.l1OnWine;
    g_fgWineAuto = (int)patchdef::PatchIniInt(L"FGOnWine", 0, g_ini.c_str()) < 0;
    g_fgWineAutoVal = h.fgOnWine;
    g_latBoot = osd::Overlay().maxLatency;
    const wchar_t* f = g_ini.c_str();
    g_configValues.Load(kConfigSettings, f);
    g_cfg.enabled = (int)GetPrivateProfileIntW(L"Menu", L"Enabled", 1, f);
    if (g_cfg.enabled) StartRematchHostResolver();
    toolsvc::Start();  // overlay + menustate services (tool_services.h); any mod draws through them
    g_cfg.layout = GetPrivateProfileIntW(L"Menu", L"Layout", 0, f) != 0;  // 0 = Settings holds the two pages; 1 = older grouped folders
    wchar_t b[96] = {};
    GetPrivateProfileStringW(L"Menu", L"Key", L"F10", b, 96, f);
    g_cfg.vk = 0;
    g_cfg.dik = 0;
    snprintf(g_cfg.keyName, sizeof(g_cfg.keyName), "None");
    if (_wcsicmp(b, L"None") != 0) {
        bool ok = false;
        for (const KeyDef& k : kKeys) {
            wchar_t wn[16];
            swprintf(wn, 16, L"%hs", k.name);
            if (!_wcsicmp(b, wn)) {
                g_cfg.vk = k.vk;
                g_cfg.dik = k.dik;
                snprintf(g_cfg.keyName, sizeof(g_cfg.keyName), "%s", k.name);
                ok = true;
            }
        }
        if (!ok) {
            MLOG("[Menu] Key=%ls is not one of F1..F12, Insert, Home, End, PageUp, PageDown, Pause, ScrollLock, None - using F10", b);
            g_cfg.vk = VK_F10;
            g_cfg.dik = 0x44;
            snprintf(g_cfg.keyName, sizeof(g_cfg.keyName), "F10");
        }
    }
    GetPrivateProfileStringW(L"Menu", L"HoldButton", L"Start", b, 96, f);
    if (!ParseHold(b, g_cfg.holdMask, g_cfg.holdName, sizeof(g_cfg.holdName))) {
        MLOG("[Menu] HoldButton=%ls not understood (use Start, Back/View, L3, R3, LB, RB, combos like L3+R3, or None) - using Start", b);
        g_cfg.holdMask = XINPUT_GAMEPAD_START;
        snprintf(g_cfg.holdName, sizeof(g_cfg.holdName), "Start");
    }
    GetPrivateProfileStringW(L"Menu", L"Gesture", L"TripleTap", b, 96, f);
    g_cfg.gesture = (_wcsicmp(b, L"Hold") == 0) ? 0 : 1;
    g_cfg.tapWindowMs = std::clamp((int)GetPrivateProfileIntW(L"Menu", L"TapWindowMs", 900, f), 300, 3000);
    g_cfg.tapGapMs = std::clamp((int)GetPrivateProfileIntW(L"Menu", L"TapGapMs", 300, f), 100, 600);
    g_cfg.swallowTaps = (int)GetPrivateProfileIntW(L"Menu", L"SwallowTaps", 1, f);
    GetPrivateProfileStringW(L"Menu", L"HoldSeconds", L"5", b, 96, f);
    g_cfg.holdMs = (int)std::lround(std::clamp(_wtof(b), 0.0, 30.0) * 1000.0);
    if (g_cfg.holdMs > 0 && g_cfg.holdMs < 500) g_cfg.holdMs = 500;
    if (btnstyle_migrate::Run(f)) MLOG("[Menu] ButtonStyle Xbox -> Auto (one-time migration, ButtonStyleMigrated=1)");  // #106253
    GetPrivateProfileStringW(L"Menu", L"ButtonStyle", L"Auto", b, 96, f);
    {
        char a[16] = {};
        WideCharToMultiByte(CP_UTF8, 0, b, -1, a, sizeof a, nullptr, nullptr);
        a[sizeof a - 1] = 0;
        g_btnStyleIni = pad_family::ParseStyle(a);  // UO #10: Auto (detected on the first frame / menu open) or an override
        menu_style::g_btnStyle = g_btnStyleIni >= 0 ? g_btnStyleIni : 0;
        InterlockedExchange(&g_btnStyleChecked, 0);
    }
    padviz::g_on = GetPrivateProfileIntW(L"Menu", L"ControllerDisplay", 0, f) ? 1 : 0;
    GetPrivateProfileStringW(L"Menu", L"ControllerDisplaySize", L"1.0", b, 96, f);
    padviz::g_size100 = std::clamp((int)std::lround(_wtof(b) * 100.0), 50, 400);
    padviz::g_posX = std::clamp((int)GetPrivateProfileIntW(L"Menu", L"ControllerDisplayX", 0, f), -100, 100);
    padviz::g_posY = std::clamp((int)GetPrivateProfileIntW(L"Menu", L"ControllerDisplayY", 0, f), -100, 100);
    GetPrivateProfileStringW(L"Menu", L"ControllerDisplayPressColor", L"White", b, 96, f);
    { char nb[96]; WideCharToMultiByte(CP_UTF8, 0, b, -1, nb, sizeof(nb), nullptr, nullptr); padviz::g_pressRGB = padviz::PressColor(nb); }
    inputhist::g_on = GetPrivateProfileIntW(L"Menu", L"InputDisplay", 0, f) ? 1 : 0;
    inputhist::g_cache = GetPrivateProfileIntW(L"Perf", L"InputHistCache", 1, f) ? 1 : 0;  // #189943
    paddebug::g_on = GetPrivateProfileIntW(L"Menu", L"PadDebug", 0, f) ? 1 : 0;  // #97485 read-only pad debug row (Input display page)
    hudhide::g_want = GetPrivateProfileIntW(L"Menu", L"HideGameHud", 0, f) ? 1 : 0;
    for (int i = 0; i < hudhide::kElemN; ++i) {  // #44877 per-element HUD hide
        wchar_t wk[64]; MultiByteToWideChar(CP_UTF8, 0, hudhide::kElems[i].key, -1, wk, 64);
        hudhide::g_elemOn[i] = GetPrivateProfileIntW(L"Menu", wk, 0, f) ? 1 : 0;
    }
    GetPrivateProfileStringW(L"Menu", L"HideHudIds", L"", b, 96, f);
    { char nb[96]; WideCharToMultiByte(CP_UTF8, 0, b, -1, nb, sizeof(nb), nullptr, nullptr); hudhide::ParseIds(nb); }
    GetPrivateProfileStringW(L"Menu", L"InputDisplaySide", L"Left", b, 96, f);
    inputhist::g_side = !_wcsicmp(b, L"Right") ? 1 : 0;
    inputhist::g_rows = std::clamp((int)GetPrivateProfileIntW(L"Menu", L"InputDisplayRows", 20, f), inputhist::kMinRows, inputhist::kMaxRows);
    GetPrivateProfileStringW(L"Menu", L"ControllerDisplayOpacity", L"0.45", b, 96, f);
    padviz::g_opacity100 = std::clamp((int)std::lround(_wtof(b) * 100.0), 20, 100);
    GetPrivateProfileStringW(L"Menu", L"Scale", L"0", b, 96, f);
    g_cfg.scale = (float)std::clamp(_wtof(b), 0.0, 8.0);
    if (g_cfg.scale > 0 && g_cfg.scale < 0.5f) g_cfg.scale = 0.5f;
    g_cfg.panelCols = std::clamp((int)GetPrivateProfileIntW(L"Menu", L"PanelWidth", 84, f), 58, 104);
    GetPrivateProfileStringW(L"Menu", L"PanelDock", L"Right", b, 96, f);
    g_cfg.panelDock = !_wcsicmp(b, L"Left") ? 1 : !_wcsicmp(b, L"Center") ? 2 : 0;
    g_cfg.panelPosX = std::clamp((int)GetPrivateProfileIntW(L"Menu", L"PanelOffsetX", 0, f), -100, 100);
    g_cfg.panelPosY = std::clamp((int)GetPrivateProfileIntW(L"Menu", L"PanelOffsetY", 0, f), 0, 100);
    g_cfg.panelHeightPct = std::clamp((int)GetPrivateProfileIntW(L"Menu", L"PanelHeight", 66, f), 50, 90);
    g_cfg.rememberPos = GetPrivateProfileIntW(L"Menu", L"RememberPosition", 1, f) ? 1 : 0;
    {
        wchar_t tb[1024];
        char nb[1024];
        GetPrivateProfileStringW(L"Menu", L"TabOrder", L"", tb, 1024, f);
        WideCharToMultiByte(CP_UTF8, 0, tb, -1, nb, sizeof(nb), nullptr, nullptr);
        g_cfg.tabOrder = taborder::Rename(taborder::Join(taborder::Split(nb)), "Combat & Practice", "Combat & Gameplay");
        GetPrivateProfileStringW(L"Menu", L"TabHidden", L"", tb, 1024, f);
        WideCharToMultiByte(CP_UTF8, 0, tb, -1, nb, sizeof(nb), nullptr, nullptr);
        g_cfg.tabHidden = taborder::Toggle(taborder::Toggle(nb, taborder::kLocked), taborder::kLocked);  // drops a hand-written "Menu"
        g_cfg.tabHidden = taborder::Rename(g_cfg.tabHidden, "Combat & Practice", "Combat & Gameplay");  // renamed in 2.0.24
    }
    g_cfg.pauseHint = (int)GetPrivateProfileIntW(L"Menu", L"PauseHint", 2, f);
    g_cfg.promptShown = GetPrivateProfileIntW(L"Menu", L"OverlayPromptShown", 0, f) != 0;  // missing key = not asked yet
    {   // v2.0.16: everyone is asked once, also a player who had turned the reminder off (overlayprompt_calc.h)
        const int ph = overlayprompt::MigratePauseHint(g_cfg.promptShown != 0, g_cfg.pauseHint);
        if (ph != g_cfg.pauseHint) MLOG("overlay prompt: PauseHint %d -> %d once, so the shortcuts popup asks (OverlayPromptShown 0)", g_cfg.pauseHint, ph);
        g_cfg.pauseHint = ph;
    }
    if (g_cfg.pauseHint > 0) g_cfg.pauseHintOn = std::clamp(g_cfg.pauseHint, 1, 2);
    {   // [Menu] OverlayKey: same key names as [Menu] Key; None = off; never the menu key itself
        GetPrivateProfileStringW(L"Menu", L"OverlayKey", L"F11", b, 96, f);
        g_cfg.ovVk = 0; g_cfg.ovDik = 0;
        snprintf(g_cfg.ovKeyName, sizeof(g_cfg.ovKeyName), "None");
        bool ok = !_wcsicmp(b, L"None");
        for (const KeyDef& k : kKeys) {
            wchar_t wn[16];
            swprintf(wn, 16, L"%hs", k.name);
            if (!_wcsicmp(b, wn)) {
                ok = true;
                if (k.vk == g_cfg.vk) { MLOG("[Menu] OverlayKey=%ls is the menu key - overlay key off", b); break; }
                g_cfg.ovVk = k.vk; g_cfg.ovDik = k.dik;
                snprintf(g_cfg.ovKeyName, sizeof(g_cfg.ovKeyName), "%s", k.name);
            }
        }
        if (!ok) MLOG("[Menu] OverlayKey=%ls is not one of F1..F12, Insert, Home, End, PageUp, PageDown, Pause, ScrollLock, None - overlay key off", b);
    }
    g_cfg.ovPad = GetPrivateProfileIntW(L"Menu", L"OverlayPad", 1, f) ? 1 : 0;  // controller twin of OverlayKey: View + D-pad Down
    g_cfg.freezeGame = GetPrivateProfileIntW(L"Menu", L"FreezeGame", 1, f) != 0;
    g_cfg.gmRepeat = GetPrivateProfileIntW(L"Menu", L"GameMenuRepeat", 1, f) ? 1 : 0;  // #137071
    g_cfg.ovMenuHide = GetPrivateProfileIntW(L"Menu", L"HideOverlaysInGameMenus", 1, f) ? 1 : 0;  // human #156704
    GetPrivateProfileStringW(L"Menu", L"GameMenuRepeatSpeed", L"Normal", b, 96, f);
    g_cfg.gmRepeatSpeed = !_wcsicmp(b, L"Slow") ? 0 : !_wcsicmp(b, L"Fast") ? 2 : 1;
    GetPrivateProfileStringW(L"Menu", L"PauseHintSource", L"Both", b, 96, f);
    g_cfg.pauseSrc = !_wcsicmp(b, L"Menu") ? 0 : !_wcsicmp(b, L"StopFlags") ? 1 : 2;
    GetPrivateProfileStringW(L"Menu", L"KeyTripleTap", L"Escape", b, 96, f);
    g_cfg.escDik = (!_wcsicmp(b, L"None") || !b[0]) ? 0 : 0x01;
    if (g_cfg.escDik && _wcsicmp(b, L"Escape") != 0 && _wcsicmp(b, L"Esc") != 0) {
        MLOG("[Menu] KeyTripleTap=%ls not understood (use Escape or None) - using Escape", b);
    }
    // GH #331: the disp32 inside each signature changes with every game build (3.00.02 moved every global), so it is checked by
    // where it points (the same global the reads use) instead of byte for byte; every other byte must still match.
    // #330: on any build - the code and its global come from Grva (pattern), every byte but the disp32 is checked
    AnyBuildCheck(g_host.knownBuild, g_host.base != nullptr);
    g_menuSigOk = g_host.base && RipSigAt(kRvaMenuA, kMenuABytes, sizeof(kMenuABytes), kMenuADisp, kRvaMenuAGlobal) &&
                  RipSigAt(kRvaMenuB, kMenuBBytes, sizeof(kMenuBBytes), kMenuBDisp, 0);
    g_ctlSigOk = g_host.base && RipSigAt(kRvaCtlOffWrap, kCtlOffWrap, sizeof(kCtlOffWrap), kCtlOffDisp, kRvaCtlMgrPtr);
    g_blkProbeOk = g_anyb.pause && g_host.base && InitInputBlockProbe();
    MLOG("game input-block list (3AA368 / 9EA884 / 438617): %s", g_blkProbeOk ? "bytes verified" : "not available");
    if (g_host.base) {  // #163749: the bytes differ -> that signal stays off
        if (!g_menuSigOk) PSkip_Off("EngineFix", "game menu signal", "PauseHintSource");
        if (!g_ctlSigOk) PSkip_Off("EngineFix", "game control-off signal", nullptr);
    }
    MLOG("game control-off signal (45BBD58 via 23AB184): %s", g_ctlSigOk ? "bytes verified" : "not available");
    MLOG("game menu signal (5A37D4 / D63C0): %s; pause hint source %s", g_menuSigOk ? "bytes verified" : "not available (stop flags only)",
         g_cfg.pauseSrc == 0 ? "Menu" : g_cfg.pauseSrc == 1 ? "StopFlags" : "Both");
    GetPrivateProfileStringW(L"Menu", L"PauseHintFlags", L"58B 58C", b, 96, f);
    {
        uint8_t m = 0;
        for (wchar_t* p = b; *p;) {
            wchar_t* e = nullptr;
            const unsigned long v = wcstoul(p, &e, 16);
            if (e == p) { ++p; continue; }
            if (v >= 0x588 && v <= 0x58D) m |= (uint8_t)(1u << (v - 0x588));
            else if (v >= 0x590 && v <= 0x595) m |= (uint8_t)(1u << (v - 0x590));
            p = e;
        }
        g_cfg.pauseMask = m ? m : 0x18;
    }
    if (g_cfg.gesture == 0 && g_cfg.holdMask && g_cfg.holdMask == XINPUT_GAMEPAD_START && g_cfg.holdMs == 0)
        MLOG("[Menu] HoldSeconds=0 with HoldButton=Start opens the menu on every Start press - consider a combo");
    MLOG("frame generation: status only; change it in the game's Options");
    g_configured = true;
    if (!g_cfg.enabled) {
        MLOG("off in ini ([Menu] Enabled=0)");
        return;
    }
    char hold[96];
    if (!g_cfg.holdMask) snprintf(hold, sizeof(hold), "none");
    else if (g_cfg.gesture == 1) snprintf(hold, sizeof(hold), "triple-tap %s (window %d ms, gap %d ms, swallow %d)", g_cfg.holdName, g_cfg.tapWindowMs, g_cfg.tapGapMs, g_cfg.swallowTaps);
    else if (g_cfg.holdMs > 0) snprintf(hold, sizeof(hold), "hold %s %.1f s", g_cfg.holdName, g_cfg.holdMs / 1000.0);
    else snprintf(hold, sizeof(hold), "press %s", g_cfg.holdName);
    MLOG("enabled - key %s, controller %s, scale %s, pause hint %s (flags mask %02X%s)", g_cfg.keyName, hold,
         g_cfg.scale > 0 ? "fixed" : "auto", g_cfg.pauseHint ? "on" : "off", g_cfg.pauseMask,
         g_anyb.pause ? "" : ", no pause detection on this game build");
    StartShrineWatch();
}

bool Enabled() { return g_configured && g_cfg.enabled && !g_disabled; }

void Disable(const char* why) {
    if (!g_configured || !g_cfg.enabled) return;
    InterlockedExchange(&g_disabled, 1);
    MLOG("disabled: %s", why);
}

void InstallInputHooks() {
    if (!Enabled()) return;
    g_padHooked = InstallPadHook();
    g_keyHooked = InstallKeyHook();
    StartInjectWatch();  // #159254
    LoadOwnXInput();
    if (!ControllerFeaturesOn()) MLOG("controller: features OFF ([General] ControllerFeatures = 0) - pad not hooked or read; the menu is keyboard only");
    else if (!g_padHooked) MLOG("controller: game's XInputGetState NOT hooked - menu buttons are polled by the mod and ALSO reach the game");
    if (!g_keyHooked) MLOG("keyboard: DirectInput NOT hooked - the menu keys are polled with GetAsyncKeyState and ALSO reach the game");
    MLOG("ready - open with %s", GestureText().c_str());
}

void OnPresent() {
    if (!Enabled()) return;
    __try {
        OnPresentImpl();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Fail("OnPresent", GetExceptionCode());
    }
    SyncFreeze();  // after every path that may have closed the menu (Close, hooks, cover, add-on request)
}

float DrawFolderNotice(unsigned W, unsigned H, float scale, bool focused) {
    char notice[2048]{};
    static bool shown=false;
    if (!updatecheck::CopyFolderNotice(notice,sizeof(notice),focused)) { shown=false; return scale; }
    if (!shown) { MLOG("folder notice visible (20 seconds): %s",notice); shown=true; }
    const float sc=scale>0 ? scale : 1.0f;
    const float pad=4*sc, lineH=(osd::kGlyphH+2)*sc;
    const size_t cols=std::max<size_t>(1,static_cast<size_t>(std::max(1.0f,((float)W-32-2*pad)/(osd::kGlyphW*sc))));
    const size_t len=strlen(notice), lines=(len+cols-1)/cols;
    osd::DrawRect(8,8,(float)W-16,(float)lines*lineH+2*pad,0xF0202020);
    for(size_t i=0;i<lines;++i) {
        char row[2048]{}; const size_t n=std::min(cols,len-i*cols);
        memcpy(row,notice+i*cols,n);
        osd::DrawText(8+pad,8+pad+(float)i*lineH,row,cGold,sc);
    }
    (void)H;
    return sc;
}

float Draw(unsigned W, unsigned H) {
    if (!Enabled()) return 0;
    __try {
        const float scale=DrawImpl(W, H);
        return DrawFolderNotice(W,H,scale,ForegroundIsGame());
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Fail("Draw", GetExceptionCode());
        return 0;
    }
}

cover_present::Identity CoverDrawn(uint64_t swapchain,uint64_t generation) {
    return {g_coverDrawnToken,g_coverSession.load(),swapchain,generation};
}
void CoverPresented(const cover_present::Ticket& ticket,uint64_t generation,int32_t result) {
    cover_present::Identity current{g_coverToken.load(),g_coverSession.load(),ticket.id.swapchain,generation};
    if(!cover_present::Accept(ticket,current,result,g_coverCancel.load()||!g_coverEnabled.load()))return;
    const uint64_t now=GetTickCount64();
    if(!CoverCaptures(now))return; // a blocked Present cannot revive an expired worker/input lease
    g_coverPresented=now;
    PublishCoverTip(now);
    const auto present=g_rematchApi.PresentCover;
    if(present)present(ticket.id.session,ticket.id.token); // try-only; no native or worker UI call
}
volatile long g_entryTip = 0;
// The notice buffer lives in the anonymous namespace above. This setter is the one the export can call.
void SetCoverNotice(const char* text) {
    g_coverNoticeColor = 0;
    if (!text || !text[0]) { g_coverNotice[0] = 0; g_coverNoticeUntil = 0; return; }
    snprintf(g_coverNotice, sizeof g_coverNotice, "%s", text);
    g_coverNoticeUntil = GetTickCount64() + 8000;
}
// overlay service toast (tool_services.h): the same corner line with its own color (COLORREF 0x00BBGGRR, 0 = white) and time
void SetCoverNoticeEx(const char* text, uint32_t colorref, int ms) {
    SetCoverNotice(text);
    if (!text || !text[0]) return;
    g_coverNoticeUntil = GetTickCount64() + (uint64_t)(ms > 0 ? ms : 8000);
    g_coverNoticeColor = colorref ? 0xFF000000u | (colorref & 0x00FFFFFFu) : 0;
}
bool CoverTipAllowed() {
    if (g_entryTip && Enabled()) return true; // Training's entry screen, not the saved AutoContinue switch
    if(!Enabled() || !TryAcquireSRWLockShared(&g_coverTipLock))return false;
    const auto lease=g_coverTipLease;
    ReleaseSRWLockShared(&g_coverTipLock);
    const uint64_t now=GetTickCount64();
    return cover_present::Captures(lease,now) && CoverCaptures(now) && g_coverEnabled.load() && !g_coverCancel.load() &&
        lease.token==g_coverToken.load() && lease.session==g_coverSession.load() &&
        lease.session==g_rematchSession.load();
}
bool IsOpen() { return g_open != 0 && !g_disabled; }
// GH #238: where the Report box's windows end. Game time stopped by the menu freeze -> its start (the fight the player stopped to
// report); game time running -> now (the box is opening). Kept until the menu closes and reopens, so typing time is not counted.
// No present-thread state here (pc #192103: presents move off the game thread under frame generation).
void MarkReportAnchor() {
    const ULONGLONG stop = g_stopTick;
    g_reportAnchorTick = stop ? stop : GetTickCount64();
}
// GH #228 / #238: ms between the Report window's end and now; 0 = game time ran until now (window ends now). Menu closed = 0.
unsigned long long ReportAnchorMs() {
    if (!g_open) return 0;
    ULONGLONG at = g_reportAnchorTick;
    if (!at) at = g_stopTick;  // a send without the box (none today): the freeze start if game time is stopped
    if (!at) return 0;
    const ULONGLONG now = GetTickCount64();
    return now > at ? now - at : 1;
}
// GH #238: perfsnap freezes its "last 10 s" while this is true: the menu stopped game time, or the Report box is open.
bool ReportWindowHeld() { return IsOpen() && (g_stopTick != 0 || g_rbOn != 0); }
int GamePauseReason() { return (int)g_pauseReason; }
bool OverlaysHiddenForGameMenu() { return g_cfg.ovMenuHide && g_ovMenuGate && !IsOpen(); }
int GameMenuRepeatGate() { return (g_gameMenuOpen ? 1 : 0) | (g_ctlOff ? 2 : 0) | (g_gameMenuStick ? 4 : 0); }  // #137478 vpad state; bit2 #140978
void LastRightStick(int* rx, int* ry, uint64_t* atMs) {
    if (rx) *rx = (int)InterlockedCompareExchange(&g_lastStickRx, 0, 0);
    if (ry) *ry = (int)InterlockedCompareExchange(&g_lastStickRy, 0, 0);
    if (atMs) *atMs = (uint64_t)InterlockedCompareExchange64(&g_lastStickMs, 0, 0);
}
void ReleaseFreeze() {  // DLL unload: give the stop request back whatever state the menu is in
    StopShrineWatch();
    InterlockedExchange(&g_open, 0);
    for (int i = 0; i < 100 && InterlockedCompareExchange(&g_freezeBusy, 1, 0) != 0; ++i) Sleep(1);
    SyncFreezeLocked();
    InterlockedExchange(&g_freezeBusy, 0);
}

void SetKeyFilter(bool (*filter)(uint8_t* keys, bool readOk)) { g_keyFilter = filter; }
void SetInputVirtual(bool (*query)(int dev, unsigned idx)) { g_inputVirtual = query; }
int InputModality() { return (int)g_modality; }

int RemoteImpl(const char* key, int set, int value, const char* text, char* reply, size_t n, unsigned timeoutMs) {
    if (!Enabled()) {
        snprintf(reply, n, "mod menu off ([Menu] Enabled = 0 or disabled this session)");
        return -1;
    }
    if (text && strlen(text) >= sizeof(g_rem.text)) {
        snprintf(reply, n, "HUD ID list too long; previous mask preserved");
        return -1;
    }
    AcquireSRWLockExclusive(&g_remLock);
    snprintf(g_rem.text, sizeof(g_rem.text), "%s", text ? text : "");
    snprintf(g_rem.key, sizeof(g_rem.key), "%s", key ? key : "");
    g_rem.set = set;
    g_rem.value = value;
    g_rem.rc = -1;
    g_rem.reply[0] = 0;
    InterlockedExchange(&g_remState, 1);
    const ULONGLONG t0 = Now();
    while (g_remState == 1 && Now() - t0 < timeoutMs) Sleep(2);
    int rc;
    if (InterlockedCompareExchange(&g_remState, 0, 1) == 1) {  // never taken
        snprintf(reply, n, "timeout: the overlay did not present for %u ms (game minimised / not rendering?)", timeoutMs);
        rc = -2;
    } else {
        while (g_remState != 3 && Now() - t0 < timeoutMs + 2000) Sleep(1);  // taken: RunRemote is short
        if (g_remState == 3) {
            snprintf(reply, n, "%s", g_rem.reply);
            rc = g_rem.rc;
        } else {
            snprintf(reply, n, "the Present thread did not finish the request");
            rc = -3;
        }
        InterlockedExchange(&g_remState, 0);
    }
    ReleaseSRWLockExclusive(&g_remLock);
    return rc;
}
int Remote(const char* key, int set, int value, char* reply, size_t n, unsigned timeoutMs) {
    return RemoteImpl(key, set, value, nullptr, reply, n, timeoutMs);
}
int RemoteHudIds(const char* ids, char* reply, size_t n, unsigned timeoutMs) {
    return RemoteImpl("HideHudIds", ids != nullptr, 0, ids, reply, n, timeoutMs);
}
const char* OpenHint() {
    static char buf[96];
    snprintf(buf, sizeof(buf), "%s", GestureText().c_str());
    return buf;
}

bool SwallowMessage(const tagMSG* m) {
    if (!g_configured || !g_cfg.enabled || g_disabled || !m) return false;
    const UINT msg = m->message;
    if (msg >= WM_KEYDOWN && msg <= WM_SYSKEYUP) g_rbKeyMsg = 1;
    if (g_open && rbox::g_on && !g_coverToken.load() && !(g_cfg.vk && (UINT)m->wParam == g_cfg.vk && msg != WM_CHAR))
        return rbox::OnMessage(m);  // #64882: typed text for the Report box (WM_CHAR included); the game sees no key
    if (g_open && !g_coverToken.load() && !rbox::g_on) {
        if (msg == WM_MOUSEWHEEL) {
            const short delta = GET_WHEEL_DELTA_WPARAM(m->wParam);
            if (delta) InterlockedAdd(&g_mouseWheel, delta > 0 ? 1 : -1);
            return true;
        }
        if (g_mouseCursorInPanel && (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP || msg == WM_LBUTTONDBLCLK ||
                                     msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP || msg == WM_RBUTTONDBLCLK))
            return true;
    }
    if (msg != WM_KEYDOWN && msg != WM_KEYUP && msg != WM_SYSKEYDOWN && msg != WM_SYSKEYUP) return false;
    LatchKeyMsg(msg, m->wParam, m->lParam, m->time);  // #106087: short taps between keyboard reads
    const UINT vk = (UINT)m->wParam;
    if(g_coverToken.load()) {
        if(vk==VK_ESCAPE && (msg==WM_KEYDOWN||msg==WM_SYSKEYDOWN)){
            if(!g_coverCancel.load())CancelCoverInput();
            return Now()<g_coverCancelUntil.load();
        }
        return CoverCaptures(Now());
    }

    if (g_cfg.vk && vk == g_cfg.vk) return true;
    if (g_cfg.ovVk && vk == g_cfg.ovVk) return true;  // [Menu] OverlayKey belongs to the mod too
    if (g_open || g_promptOn || g_keyLatch)
        for (const NavKey& k : kNavKeys)
            if (k.vk == vk && (g_open || g_promptOn || ((uint32_t)g_keyLatch & k.bit))) return true;
    return false;
}

}  // namespace menu

// Nioh3EngineFix_LoadScreen(on, title, stage): full-screen loading screen (black, title, moving bar, stage line) drawn by the overlay until
// called with on = 0. title/stage may be null (kept). Any thread. Returns 1 when the menu overlay is enabled (it draws it), else 0.
extern "C" __declspec(dllexport) int Nioh3EngineFix_MaskGameButtons(int mask, int ms) {
    InterlockedExchange64(&menu::g_gameMaskUntil, (LONG64)(GetTickCount64() + (ms > 0 ? (ULONGLONG)ms : 0)));
    InterlockedExchange(&menu::g_gameMask, ms > 0 ? mask : 0);
    return menu::Enabled() ? 1 : 0;
}
// #9664/#9670 Nioh3EngineFix_MenuOpen(): 1 while the mod menu (host of the Boss Rematch pages) is open. Nioh3Training reads it so a pad A press
// near the Return gate opens the gate page only when no menu is up (the A that picks a menu row must not reopen the page).
extern "C" __declspec(dllexport) int Nioh3EngineFix_MenuOpen() { return menu::g_open ? 1 : 0; }
// pc2 #145252 (TASK #145294): Boss Rematch reads this game menu gate (#137071/#183: menu signal, time stop or control-off
// bit 0, debounced in PauseDetect) so a d-pad / stick-as-d-pad pulse inside a game menu is never taken as a soul core press.
// One gate for both mods: bit 0 = a game menu holds the pad, bit 1 = the mod menu is open.
// human #156704: 1 while the mod's overlays should hide for an open game menu (menu::OverlaysHiddenForGameMenu); Training and
// Boss Rematch ask it from their overlay threads. Absent in older EngineFix builds (callers then keep their overlays on).
extern "C" __declspec(dllexport) int Nioh3EngineFix_OverlayHide() { return menu::OverlaysHiddenForGameMenu() ? 1 : 0; }
extern "C" __declspec(dllexport) int Nioh3EngineFix_GameMenuGate() { return (menu::GameMenuRepeatGate() & 1) | (menu::IsOpen() ? 2 : 0); }
// #13796 safety net: Nioh3Training asks to close the mod menu when a native modal (the game's own Yes/No box) opened at the Return object,
// so our menu never masks the pad over a box the player must answer. Any thread; the close itself runs on the overlay's Present.
extern "C" __declspec(dllexport) int Nioh3EngineFix_MenuClose(const char* why) {
    if (why) { char b[96]; snprintf(b, sizeof b, "%s", why); if (menu::g_log) menu::g_log("MENU: close requested by an add-on: %s", b); }
    InterlockedExchange(&menu::g_extCloseReq, 1); return menu::g_open ? 1 : 0;
}
extern "C" __declspec(dllexport) int Nioh3EngineFix_EntryTip(int on) {
    InterlockedExchange(&menu::g_entryTip, on ? 1 : 0);
    return menu::Enabled() ? 1 : 0;
}
// One line on the game view, no black rectangle. Training calls this when a Fight now rescue gives up
// so the loading cover can come down and the player can still read what to do. Any thread. 8 seconds.
extern "C" __declspec(dllexport) int Nioh3EngineFix_Note(const char* text) {
    menu::SetCoverNotice(text);
    return menu::Enabled() ? 1 : 0;
}
extern "C" __declspec(dllexport) int Nioh3EngineFix_LoadScreen(int on, const char* title, const char* stage) {
    AcquireSRWLockExclusive(&menu::g_lsLock);
    if (title) snprintf(menu::g_lsTitle, sizeof(menu::g_lsTitle), "%s", title);
    if (stage) snprintf(menu::g_lsStage, sizeof(menu::g_lsStage), "%s", stage);
    ReleaseSRWLockExclusive(&menu::g_lsLock);
    InterlockedExchange(&menu::g_lsOn, on ? 1 : 0);
    return menu::Enabled() ? 1 : 0;
}
extern "C" __declspec(dllexport) uint32_t Nioh3EngineMenuHostVersion() {
    const uint64_t tick = menu::g_rematchRendererTick.load();
    return menu::Enabled() && tick && GetTickCount64() - tick < 1500 ? rematch_menu_bridge::kVersion : 0u;
}
#include "../../shared/rush_hud_abi.h"
#include "tool_services.h"  // overlay / menustate tool services (batch D)
