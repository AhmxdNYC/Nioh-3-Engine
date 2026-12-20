#include <atomic>
#include "../shared/gamerva.h"
// osd.cpp - in-game overlay for Nioh3EngineFix (see osd.h and notes\osd-design.md).
//
// How it works
//   1. A background thread waits until the engine runs frames (known build: frame counter G+0x610 advancing), then
//      creates a throw-away D3D12 device/queue/swapchain on a hidden window with the SYSTEM d3d12.dll / dxgi.dll
//      (Windows: the real DXGI; Proton: DXVK's dxgi + vkd3d-proton) to learn the swapchain class's vtable, releases
//      it again, and swaps vtable slots 8 (Present), 22 (Present1) and 38 (SetColorSpace1) for our hooks.
//      Every swapchain of that class shares the vtable, so the hook sees the game's bottom-most Present: with FSR
//      frame generation that is the FidelityFX presenter thread presenting real AND generated frames; without it,
//      the engine's present thread. Steam overlay / RTSS inline hooks stay in the chain (we call the original).
//   2. In the hook (outermost call only, never for DXGI_PRESENT_TEST) we count presents, sample the engine, and draw:
//      the swapchain's own queue (IDXGISwapChain::GetDevice(ID3D12CommandQueue)), one command list from a ring of 4
//      allocators, back buffer PRESENT -> RENDER_TARGET -> PRESENT, one instanced draw of glyph quads (font in a
//      constant buffer, shaders precompiled DXBC), ExecuteCommandLists + Signal, then the original Present.
//      No back-buffer reference is kept between frames, so the game's ResizeBuffers is never blocked.
//   3. Fail-safe: every call is checked; any failure disables drawing (the hook keeps passing through) and logs why.
//      Drawing runs under SEH. A busy lock or an unfinished GPU slot skips the overlay for that frame - never blocks.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../Nioh3EngineFix/src/patch_defaults.h"
#include <d3d12.h>
#include <dxgi1_4.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <cwchar>

#include <intrin.h>
#pragma intrinsic(_ReturnAddress)
#include "../perf/gimerge.h"
#include "hitchfeed_calc.h"  // #292: hitchlog fed from the FG proxy present too, once per frame
#include "../loading/vtdisk.h"
#include "../crash_guards/loop_breaker.h"
#include "../perf/gpuopt.h"
#include "../crash_guards/devremoved.h"
#include "../perf/gpuprof.h"
#include "../perf/fgstamp.h"
#include "../Nioh3EngineFix/src/menu.h"
#include "../input/padlat.h"
#include "osd/present_site.h"  // 2.0.28: hook site of the Present tool (FramePacing's present filters)
#include "../perf/upmirror.h"
#include "../perf/scenemirror.h"
#include "../perf/cbvstage.h"
#include "hitchlog.h"
#include "perfsnap.h"
#include "osd.h"
#include "../crash_guards/crashreport.h"
#include "../crash_guards/dxgidiag.h"
#include "../perf/psoswap.h"
#include "../perf/tilestats.h"
#include "../perf/samelook.h"
#include "../perf/dsubcount.h"
#include "../perf/livectl.h"
#include "osd_font.h"
#include "../shared/osd_stroke_data.h"
#include "padviz.h"
#include "../perf/fwarp.h"
#include "inputhist_draw.h"
#include "rushhud_calc.h"  // Boss Rush HUD texts + places (osd/rushhud.h draws them)
#include "../common/style_text.h"  // the Style Meter's text look, shared (Boss Rush HUD)
#pragma comment(lib, "gdi32.lib")  // the Boss Rush HUD draws its text with GDI (osd/rushhud.h)
#include "osd_shaders.h"
#include "padviz_atlas_data.h"
#include "padviz_png.h"
#include "../perf/presenter_role.h"
#include "../perf/fgrates.h"
#include "../shared/pattern_skip.h"  // #169438: report line when an unknown build turns a feature off

// diagnostics exported by caves.asm (VRR). vrr_scale stays 1.0 when the VRR group is not installed.
extern "C" {
extern float vrr_scale;
extern uint32_t vrr_fpsOut;
extern uint32_t vrr_tier;
extern uint32_t vrr_floorOn, vrr_floorEnters;
extern uint32_t vrr_ovrFrames, vrr_ovrVal, vrr_teFrames, vrr_clampFrames, vrr_teArm;  // GH #155, written by caveFps
extern uint64_t vrr_clampLostNs;  // Tier120Floor (GitHub #98), written by the VRR cave
void GovTraceTick();  // dllmain.cpp, [VRR] GovTrace (GitHub #98)
extern uint32_t vrr_capCur;
}

namespace osd {
namespace {

#include "osd/addresses.h"

#include "osd/hooks.h"

#include "osd/helpers.h"

#include "osd/stats.h"

#include "osd/layers.h"

#include "osd/rushhud.h"

#include "osd/fade.h"

#include "osd/draw_ctx.h"

#include "osd/latency.h"

#include "osd/install.h"

}  // namespace

OverlaySettings& Overlay() { return g_cfg; }

void SetRateSink(void (*fn)(double rendered, double ticks)) { g_rateSink = fn; }

unsigned long GamePresentTid() { return g_gamePresentTid; }

int64_t GameFrames() {
    const int64_t g = g_nGame;
    if (g) return g;
    int64_t n = 0;
    for (const ScCount& e : g_sc)
        if (e.sc) n += e.n;
    return n;
}

int64_t LastPresentQpc() {
    int64_t last = 0;
    for (const ScCount& e : g_sc) {
        const int64_t t = e.last;
        if (e.sc && t > last) last = t;
    }
    return last;
}

bool ShowNotice(const char* const* lines, int n, float seconds) {
    if (!lines || n <= 0) return false;
    // claim the slot (none or a finished notice -> 4) before writing: the draw code reads the text only in states 1 and 2
    if (InterlockedCompareExchange(&g_noticeState, 4, 0) != 0 && InterlockedCompareExchange(&g_noticeState, 4, 3) != 3) return false;
    n = std::min(n, 4);
    for (int i = 0; i < n; ++i) g_noticeText[i] = lines[i] ? lines[i] : "";
    g_noticeLines = n;
    g_noticeSecs = std::clamp(seconds, 3.0f, 120.0f);
    InterlockedExchange(&g_noticeState, 1);
    return true;
}

bool NoticeDone() { return g_noticeState == 3; }
LatencyStatus Latency() {
    LatencyStatus s;
    s.want = g_cfg.maxLatency;
    // prefer the drawing chain (the game's own), else the swapchain that presented last
    const LatEntry* e = nullptr;
    for (const LatEntry& x : g_lat)
        if (x.sc && x.sc == g_ctx.sc && x.state) e = &x;
    if (!e)
        for (const LatEntry& x : g_lat)
            if (x.sc && x.sc == g_latLast) e = &x;
    if (!e) return s;
    // a waitable chain anywhere counts as applicable (with FG the presenter's inner chain may not be waitable)
    for (const LatEntry& x : g_lat)
        if (x.sc && x.state == 1 && e->state != 1) e = &x;
    s.game = e->game;
    s.cur = e->cur;
    s.state = e->state;
    return s;
}
int DefaultOffsetY(int pos) { (void)pos; return 0; }  // #38193: the FPS overlay's top edge matches the mod menu panel (12 px), no 160 px drop
int OffsetX() { return g_cfg.offUser ? g_cfg.offX : 0; }
int OffsetY() { return g_cfg.offUser ? g_cfg.offY : DefaultOffsetY(g_cfg.pos); }

const char* PositionName(int pos) {
    static const char* const k[4] = {"TopLeft", "TopRight", "BottomLeft", "BottomRight"};
    return k[pos & 3];
}
float CounterScale(unsigned H) { return CounterScaleImpl(H * 16 / 9, H); }
void DrawRect(float x, float y, float w, float h, uint32_t abgr) { AddQuad(x, y, w, h, kSolid, abgr); }
bool DrawCoverRect(float w,float h) { const int before=g_n;AddQuad(0,0,w,h,kSolid,0xFF000000);return g_n==before+1; }
float DrawText(float x, float y, const char* text, uint32_t abgr, float scale) { return AddText(x, y, text, abgr, scale); }
void DrawSprite(float x, float y, float w, float h, float u0, float v0, float u1, float v1, uint32_t abgr) {
    AddQuad(x, y, w, h, kSprite, abgr, u0, v0, u1, v1);
}

const char* FgTypeName(int v) {
    switch (v) {
        case 0: return "OFF";
        case 1: return "DLSS";
        case 2: return "FSR";
        case 3: return "XeSS";
        default: return nullptr;
    }
}

FgStatus FrameGen() {
    FgStatus s;
    const int64_t now = Qpc();
    if (g_info.known) {
        s.setting = ReadCfg(kRvaFrameGen);
        s.upscaler = ReadCfg(kRvaUpscaler);
        if (!FgTypeName(s.setting)) s.setting = -1;
        if (!FgTypeName(s.upscaler)) s.upscaler = -1;
    }
    s.measured = g_st.haveRates && g_st.haveReal;
    s.active = g_st.fgActive;
    s.presenter = g_fsrTid && g_lastFsrPresent && Secs(now - g_lastFsrPresent) < 2.0;
    s.realFps = g_st.realFps;
    s.presentFps = g_st.presentFps;
    s.gameThreadFps = g_st.gameThreadFps;
    s.presenterFps = g_st.presenterFps;
    s.pauseReason = menu::GamePauseReason();
    s.tickFps = g_st.tickFps;
    if (g_fgSwitchAt) s.sinceSwitch = Secs(now - g_fgSwitchAt);
    if (s.setting < 0) s.state = kFgUnknown;
    else if (s.setting == 0) s.state = kFgOff;
    else if (s.active) s.state = kFgRunning;
    else if (!s.measured || s.sinceSwitch < 12.0) s.state = kFgStarting;
    else if (s.pauseReason || s.presenter) s.state = kFgPaused;  // presenter alive, no extra frames: menu / loading / cutscene
    else s.state = kFgNotRunning;
    return s;
}

int FgStateText(const FgStatus& s, char* buf, size_t n) {
    switch (s.state) {
        case kFgOff: snprintf(buf, n, "OFF"); return 0;
        case kFgRunning: snprintf(buf, n, "ON - running (%.0f -> %.0f fps)", s.realFps, s.presentFps); return 1;
        case kFgPaused:
            snprintf(buf, n, "ON - paused (%s)", s.pauseReason == 1 ? "game menu open" : s.pauseReason == 2 ? "game paused"
                                                : s.pauseReason == 3 ? "loading" : "menu/loading/cutscene");
            return 2;
        case kFgNotRunning: snprintf(buf, n, "ON - NOT running (no presenter thread)"); return 3;
        case kFgStarting: snprintf(buf, n, "ON - %s", s.measured ? "switching..." : "measuring..."); return 3;
        default: snprintf(buf, n, "unknown build"); return 0;
    }
}

// The setting is only the request: the engine builds the FG swapchain on its display reset (notes\frame-generation.md).
const char* FgReason(const FgStatus& s) {
    if (s.setting <= 0) return nullptr;
    if (s.sinceSwitch < 12.0 && !s.active) return "switching - the game is rebuilding its swapchain (a few seconds)";
    if (!s.measured || s.active) return nullptr;
    if (s.presenter) return "FSR presenter runs but adds no frames (menu, cutscene or loading screen?)";
    switch (s.setting) {
        case 2:
            return g_info.wine.empty() ? "no FSR presenter thread: the FG swapchain was not created - see the log"
                                       : "no FSR presenter thread: FG swapchain not created (Proton/vkd3d?) - see the log";
        case 1: return "DLSS FG selected but no generated frames reach the screen - try FSR";
        default: return "XeSS FG selected but no generated frames reach the screen - try FSR";
    }
}

void NoteFgSwitch() { g_fgSwitchAt = Qpc(); }

void Start(const StartupInfo& si) {
    g_log = si.log;
    dxgidiag::Start(si);
    QueryPerformanceFrequency(&g_freq);
    g_info.version = si.version ? si.version : "";
    g_info.wine = si.wine ? si.wine : "";
    g_info.skippedNames = si.skippedNames ? si.skippedNames : "";
    while (!g_info.skippedNames.empty() && g_info.skippedNames.back() == ' ') g_info.skippedNames.pop_back();
    g_info.base = si.base;
    // #330 / #anybuild: engine readouts on the known build and on any other DLC2 build whose overlay addresses (osd.cpp and its
    // osd/*.h parts, rvas.json; osd.h kAnyBuildOsd) are all found by pattern; every read is guarded (Rd)
    uint32_t miss = 0;
    int nMiss = 0;
    g_info.known = si.base && gamerva::SitesOk(si.knownBuild, kAnyBuildOsd, &miss, &nMiss);
    if (!si.knownBuild && si.base) {
        if (g_info.known) OLOG("other game build - engine readouts on (addresses found by pattern)");
        else OLOG("engine readouts off on this game build - %s", gamerva::SitesWhy(si.knownBuild, miss, nMiss));
    }
    g_info.vrr = si.vrr;
    g_info.applied = si.applied;
    g_info.skipped = si.skipped;
    g_info.l1 = si.l1;
    g_info.f1 = si.f1;
    if (si.iniPath) {
        const wchar_t* f = si.iniPath;
        auto I = [&](const wchar_t* sec, const wchar_t* key, int def) { return (int)patchdef::SecIniInt(sec, key, def, f); };
        g_cfg.fpsCounter = I(L"Overlay", L"FpsCounter", g_cfg.fpsCounter);
        g_cfg.frameTime = I(L"Overlay", L"FrameTime", g_cfg.frameTime);
        g_cfg.speed = I(L"Overlay", L"SpeedFactor", g_cfg.speed);
        g_cfg.popup = I(L"General", L"StartupPopup", g_cfg.popup);
        g_cfg.scale = std::clamp(IniFloat(f, L"Overlay", L"Scale", g_cfg.scale), 0.5f, 6.0f);
        g_cfg.brightness = std::clamp(IniFloat(f, L"Overlay", L"Brightness", g_cfg.brightness), 0.1f, 4.0f);
        g_cfg.popupSeconds = std::clamp(IniFloat(f, L"General", L"StartupPopupSeconds", g_cfg.popupSeconds), 2.0f, 60.0f);
        g_cfg.popupDelay = std::clamp(IniFloat(f, L"General", L"StartupPopupDelay", g_cfg.popupDelay), 0.0f, 60.0f);
        wchar_t pos[32] = {};
        GetPrivateProfileStringW(L"Overlay", L"Position", L"TopLeft", pos, 32, f);
        g_cfg.pos = !_wcsicmp(pos, L"TopRight") ? 1 : !_wcsicmp(pos, L"BottomLeft") ? 2 : !_wcsicmp(pos, L"BottomRight") ? 3 : 0;
        g_anyThreadQueue = I(L"Debug", L"OsdAnyThreadQueue", 0) != 0;
        if (g_anyThreadQueue)
            OLOG("[Debug] OsdAnyThreadQueue=1: TEST ONLY - the overlay may draw on another thread's queue (old fallback, "
                 "known to remove the device under FSR FG)");
        {  // -1 = auto by OS: 1 under Wine/Proton (lowest latency, explicit under vkd3d), 0 on native Windows (the game's 1 is already lowest)
            int ml = I(L"Latency", L"MaxFrameLatency", 0);
            g_cfg.maxLatencyAuto = ml < 0;
            if (ml < 0) {
                HMODULE nt = GetModuleHandleW(L"ntdll.dll");
                const bool wn = nt && GetProcAddress(nt, "wine_get_version");
                ml = wn ? 1 : 0;
                OLOG("auto MaxFrameLatency = %d (%s)", ml, wn ? "Proton/Wine" : "native Windows");
            }
            g_cfg.maxLatency = std::clamp(ml, 0, 16);
        }
        {  // [Latency] FrameWarp (fwarp.h): default 0 = off (zero hooks / zero writes / stock behavior)
            fwarp::Cfg fc;
            fc.mode = I(L"Latency", L"FrameWarp", 0);
            fc.fgOn = I(L"Latency", L"FrameWarpFgOn", 1);
            fc.fgOff = I(L"Latency", L"FrameWarpFgOff", 0);
            fc.lag = I(L"Latency", L"FrameWarpLag", 1);
            fc.maxDeg = IniFloat(f, L"Latency", L"FrameWarpMaxDeg", 12.f);
            fc.flip = I(L"Latency", L"FrameWarpFlip", 0);
            fc.logFrames = I(L"Latency", L"FrameWarpLog", 300);
            fc.uiSplit = I(L"Latency", L"FrameWarpUiSplit", 1);
            fc.predict = I(L"Latency", L"FrameWarpPredict", 1);
            fc.capturePrepare = I(L"Latency", L"FrameWarpCapturePrepare", 0);
            fwarp::Init(g_log, fc, si.base ? (uintptr_t)si.base : (uintptr_t)GetModuleHandleW(nullptr));
        }
        const int ox = I(L"Overlay", L"OffsetX", -99999), oy = I(L"Overlay", L"OffsetY", -99999);
        if (ox != -99999 || oy != -99999) {  // pixels at 1080p; a missing key keeps the corner default
            g_cfg.offUser = true;
            g_cfg.offX = std::clamp(ox == -99999 ? 0 : ox, -1900, 1900);
            g_cfg.offY = std::clamp(oy == -99999 ? DefaultOffsetY(g_cfg.pos) : oy, -1060, 1060);
        }
    }
    if (g_cfg.maxLatency) OLOG("MaxFrameLatency=%d (applied to waitable swapchains as they present)", g_cfg.maxLatency);
    OLOG("FpsCounter=%d FrameTime=%d SpeedFactor=%d StartupPopup=%d Position=%d Scale=%.2f Offset=%d,%d (px at 1080p)", g_cfg.fpsCounter,
         g_cfg.frameTime, g_cfg.speed, g_cfg.popup, g_cfg.pos, g_cfg.scale, OffsetX(), OffsetY());
    presite::Api();  // 2.0.28: attach as the Present tool's hook site before anything asks presite::Wanted()
    OLOG("%s", presite::g_attach == 1 ? "Present tool: this overlay is the hook site (present filters run here)"
               : presite::g_attach == 0 ? "Present tool: another module is the hook site - no present filter runs here"
                                        : "Present tool not loaded (Mods\\Tools\\Present) - no present filter runs (Frame Pacing's VrrPresent / present-mode log)");
    if (!g_cfg.fpsCounter && !g_cfg.popup && !menu::Enabled() && !padlat::WantsPresentHook() && !presite::Wanted() &&
        !upmirror::WantsPresentHook() && !scenemirror::Wanted() && !cbvstage::WantsEclHook() && !dxgidiag::Enabled() &&
        !hitchlog::Enabled() && !fwarp::On()) {
        OLOG("overlay off in ini ([Overlay] FpsCounter=0, [General] StartupPopup=0, [Menu] Enabled=0) and no present filter added "
             "(Frame Pacing: [Debug] PresentModeLog=0, [Latency] VrrPresent=0) - no Present hook");
        return;
    }
    if (HANDLE h = CreateThread(nullptr, 0, InstallThread, nullptr, 0, nullptr)) CloseHandle(h);
    else OLOG("CreateThread failed (%lu)", GetLastError());
}

// #189943 InputHistCache counters (frames the input history panel was replayed / rebuilt)
void InputHistCacheStats(uint64_t* hits, uint64_t* misses) {
    *hits = g_ihHits.load(std::memory_order_relaxed);
    *misses = g_ihMisses.load(std::memory_order_relaxed);
}
}  // namespace osd

// C API for Nioh3Training (GetProcAddress on Nioh3EngineFix.asi). Works only while the overlay hook is installed (FpsCounter / popup / menu on).
//   Nioh3EngineFix_Fade(1, ms)  ramp to black over ms; (0, ms) ramp back to clear. Continues from the current alpha. Returns 1.
//   Nioh3EngineFix_FadeAlpha()  current alpha 0..255 (what the last frame drew), -1 when the overlay is not drawing yet.
extern "C" __declspec(dllexport) int Nioh3EngineFix_Fade(int on, int ms) {
    using namespace osd;
    const int64_t now = Qpc();
    const float cur = FadeAlphaAt(now);
    AcquireSRWLockExclusive(&g_fadeLock);
    g_fade.from = cur;
    g_fade.to = on ? 255.0f : 0.0f;
    g_fade.t0 = now;
    g_fade.ms = ms < 1 ? 1.0f : (float)ms;
    ReleaseSRWLockExclusive(&g_fadeLock);
    InterlockedExchange(&g_fadeActive, 1);
    return 1;
}
// Boss Rush HUD (Nioh3BossRematch, shared/rush_hud_abi.h): the run panel / end-of-run card, drawn into the game's frame by osd/rushhud.h.
//   Nioh3EngineFix_RushHud(hud)  copies the snapshot (null / mode HIDE hides it now); refresh it at least every N3RUSHHUD_STALE_MS.
//                                Returns 1 when accepted (the overlay may still be off: Nioh3EngineFix_LayerLive tells).
extern "C" __declspec(dllexport) int Nioh3EngineFix_RushHud(const N3RushHud* hud) { return osd::RushHudSet(hud); }
extern "C" __declspec(dllexport) int Nioh3EngineFix_FadeAlpha(void) {
    using namespace osd;
    if (!g_ctx.ok || !g_ctx.sc) return -1;
    return (int)(FadeAlphaAt(Qpc()) + 0.5f);
}

// External image layers (Nioh3Training's style meter = 0, boss fight result card = 1), drawn into the game's frames.
//   Nioh3EngineFix_LayerSet(id, x, y, w, h, refW, refH, px, stride, alpha)
//     x, y: top-left in the game window's client pixels, refW x refH that client size (scaled to the back buffer); w x h image size.
//     px: premultiplied BGRA rows `stride` bytes apart (copied before returning), or null to keep the last image and only move it,
//     change alpha (0..1) or keep it alive: a layer that is not set again for 1 s is hidden. Returns 1 when accepted.
//   Nioh3EngineFix_LayerHide(id)  stops drawing it.
//   Nioh3EngineFix_LayerLive()    1 while the overlay draws into the game's frames (a frame presented in the last 0.5 s and the layer
//                                 textures work); 0 = use your own window instead.
extern "C" __declspec(dllexport) int Nioh3EngineFix_LayerSet(int id, int x, int y, int w, int h, int refW, int refH, const void* px,
                                                             int stride, float alpha) {
    return osd::LayerSetImpl(id, x, y, w, h, refW, refH, px, stride, alpha);
}
extern "C" __declspec(dllexport) void Nioh3EngineFix_LayerHide(int id) { osd::LayerHideImpl(id); }
extern "C" __declspec(dllexport) int Nioh3EngineFix_LayerLive(void) {
    using namespace osd;
    if (g_layerFail || g_disabled || !g_ctx.ok || !g_ctx.sc) return 0;
    const int64_t last = g_ctx.lastPresent;
    return last && Secs(Qpc() - last) < 0.5 ? 1 : 0;
}
