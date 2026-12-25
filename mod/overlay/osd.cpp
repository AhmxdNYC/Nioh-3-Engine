#include <atomic>
#include "../shared/gamerva.h"
// osd.cpp - the in-game overlay (see osd.h and notes\osd-design.md).
//
// How it works
//   The Present tool (mod/tools/present) hooks the game's Present and queue calls and calls this file as one of its clients (osd/client.h):
//   it says when the engine renders, on which thread, device and queue drawing is safe, and hands over the back buffer. Per frame this
//   file samples the engine, builds the quads (counter, popup, controller, input, menu) and draws them with one command list from a ring of
//   4 allocators: back buffer PRESENT -> RENDER_TARGET -> PRESENT, instanced glyph quads (font in a constant buffer, shaders
//   precompiled DXBC), ExecuteCommandLists + Signal.
//   Fail-safe: every call is checked; a failure stops the drawing on that swapchain and is logged. An unfinished GPU slot skips the
//   overlay for that frame rather than stall the game. Without the tool there is no overlay and no menu, and the player is told.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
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

#include "../n3engine/src/core_api.h"  // first: n3svc.h only has N3SvcGet after it
#include "../shared/abi/overlay_abi.h"
#include "../shared/abi/present_abi.h"
#include "../shared/abi/efstatus_abi.h"
#include "menu_host.h"
#include "osd.h"
#include "osd/missing_tool.h"
#include "osd_font.h"
#include "../shared/osd_stroke_data.h"
#include "padviz.h"
#include "inputhist_draw.h"
#include "rushhud_calc.h"  // Boss Rush HUD texts + places (osd/rushhud.h draws them)
#include "../common/style_text.h"  // the Style Meter's text look, shared (Boss Rush HUD)
#pragma comment(lib, "gdi32.lib")  // the Boss Rush HUD draws its text with GDI (osd/rushhud.h)
#include "osd_shaders.h"
#include "padviz_atlas_data.h"
#include "padviz_png.h"
#include "../shared/ef_ctx_keys.h"
#include "../shared/fg_state_calc.h"
#include "../shared/pattern_skip.h"  // #169438: report line when an unknown build turns a feature off

namespace osd {
namespace {

#include "osd/addresses.h"

#include "osd/helpers.h"

#include "osd/stats.h"

#include "osd/layers.h"

#include "osd/rushhud.h"

#include "osd/fade.h"

#include "osd/draw_ctx.h"

#include "osd/client.h"

float IniFloat(const wchar_t* ini, const wchar_t* sec, const wchar_t* key, float def) {
    wchar_t b[64] = {};
    GetPrivateProfileStringW(sec, key, L"", b, 64, ini);
    if (!b[0]) return def;
    wchar_t* e = nullptr;
    double v = wcstod(b, &e);
    return e == b ? def : (float)v;
}

}  // namespace

OverlaySettings& Overlay() { return g_cfg; }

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
bool MenuPictureSwap(std::vector<uint8_t>& px, int w, int h, int y0, int y1) { return MenuPictureSwapImpl(px, w, h, y0, y1); }
void MenuPictureShow(int x, int y, unsigned W, unsigned H, float alpha) { MenuPictureShowImpl(x, y, W, H, alpha); }
bool MenuPictureHide() { return MenuPictureHideImpl(); }
bool MenuPictureWorks() { return MenuPictureWorksImpl(); }
float DrawText(float x, float y, const char* text, uint32_t abgr, float scale) { return AddText(x, y, text, abgr, scale); }
void DrawSprite(float x, float y, float w, float h, float u0, float v0, float u1, float v1, uint32_t abgr) {
    AddQuad(x, y, w, h, kSprite, abgr, u0, v0, u1, v1);
}

namespace {
DWORD WINAPI MissingToolThread(LPVOID text) {
    MessageBoxW(nullptr, static_cast<const wchar_t*>(text), missing_tool::kTitle, MB_OK | MB_ICONWARNING | MB_TOPMOST | MB_SETFOREGROUND);
    return 0;
}
void TellToolMissing(bool old) {
    missing_tool::In in;
    in.old = old;
    in.menu = g_menu->enabled();
    in.counter = g_cfg.fpsCounter != 0;
    in.popup = g_cfg.popup != 0;
    if (const wchar_t* t = missing_tool::Text(in))  // its own thread: the game goes on
        if (HANDLE h = CreateThread(nullptr, 0, MissingToolThread, const_cast<wchar_t*>(t), 0, nullptr)) CloseHandle(h);
}
}  // namespace

void Start(const StartupInfo& si) {
    g_log = si.log;
    QueryPerformanceFrequency(&g_freq);
    g_info.core = si.core;
    g_info.owner = si.owner ? si.owner : "Overlay";
    g_menu = si.menu ? si.menu : &kNoMenu;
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
    if (si.iniPath) {
        const wchar_t* f = si.iniPath;
        auto I = [&](const wchar_t* sec, const wchar_t* key, int def) { return (int)GetPrivateProfileIntW(sec, key, def, f); };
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
        const int ox = I(L"Overlay", L"OffsetX", -99999), oy = I(L"Overlay", L"OffsetY", -99999);
        if (ox != -99999 || oy != -99999) {  // pixels at 1080p; a missing key keeps the corner default
            g_cfg.offUser = true;
            g_cfg.offX = std::clamp(ox == -99999 ? 0 : ox, -1900, 1900);
            g_cfg.offY = std::clamp(oy == -99999 ? DefaultOffsetY(g_cfg.pos) : oy, -1060, 1060);
        }
    }
    OLOG("FpsCounter=%d FrameTime=%d SpeedFactor=%d StartupPopup=%d Position=%d Scale=%.2f Offset=%d,%d (px at 1080p)", g_cfg.fpsCounter,
         g_cfg.frameTime, g_cfg.speed, g_cfg.popup, g_cfg.pos, g_cfg.scale, OffsetX(), OffsetY());
    // The Present tool holds every hook and knows which thread and queue are safe to draw on: without it nothing is drawn.
    const bool wanted = g_cfg.fpsCounter || g_cfg.popup || g_menu->enabled();
    if (!wanted)
        OLOG("overlay off in ini ([Overlay] FpsCounter=0, [General] StartupPopup=0, [Menu] Enabled=0): the game is not hooked for it");
    const Tool tool = AddClient(wanted);
    if (tool == Tool::Ok) return;
    OLOG("Present tool %s (Mods\\Tools\\Present) - no menu and no overlay this session", tool == Tool::Old ? "too old" : "missing");
    TellToolMissing(tool == Tool::Old);  // before Disable: it asks whether the menu is wanted
    g_menu->disable("the Present tool is missing");
}

int Fade(int on, int ms) {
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
int FadeAlpha() { return Drawing() ? (int)(FadeAlphaAt(Qpc()) + 0.5f) : -1; }
int RushHud(const N3RushHud* hud) { return RushHudSet(hud); }
int LayerSet(int id, int x, int y, int w, int h, int refW, int refH, const void* px, int stride, float alpha) {
    return LayerSetImpl(id, x, y, w, h, refW, refH, px, stride, alpha);
}
void LayerHide(int id) { LayerHideImpl(id); }
int PanelAt(int i, int r[6]) { return PanelAtImpl(i, r); }
static std::atomic<const N3EfStatus*> g_efStatus{nullptr};
int SetEfStatus(const N3EfStatus* st) {
    g_efStatus = st;
    return 1;
}
const N3EfStatus* EfStatus() {
    const N3EfStatus* st = g_efStatus;
    return N3_SVC_HAS(st, N3EfStatus, vrr) ? st : nullptr;
}
int LayerLive() {
    for (int i = 0; i < kLayers; ++i)
        if (i != kMenuLayer && LayerFailed(i)) return 0;  // no id here: the mods use their own windows until it works again
    return Drawing() && g_lastTick && Secs(Qpc() - g_lastTick) < 0.5 ? 1 : 0;
}
}  // namespace osd
