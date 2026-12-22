// tool_services.h - EngineFix publishes the "overlay" and "menustate" tool services (shared/abi/overlay_abi.h, menustate_abi.h;
// tools plan 3.3, batch D). EngineFix stays the renderer (user decision); any mod draws through these tables and none looks this DLL
// up (tools/fastrel/tests/test_links.py). The Nioh3EngineFix_* exports below them are only this module's own function bodies.
// Published from Nioh3Mod_Init (dllmain.cpp), which the loader calls right after loading this DLL: every mod loaded later finds the
// services at once, also in its own Init. Start() publishes again from the menu's start (the same table, a no-op) and covers a run
// without that call: a small thread waits for Core v4.
// Included at the end of menu.cpp (after the exports it points at).
#pragma once
#include "../../shared/abi/n3svc.h"
#include "../../shared/abi/overlay_abi.h"
#include "../../shared/abi/menustate_abi.h"
#include "menu/menu_remote_svc.h"  // menustate v4: the test-tool part
#include "menu/menu_input_svc.h"   // menustate v5: what the input hooks know

namespace toolsvc {
// The overlay bodies live in overlay/osd.cpp, linked into the .asi but not into the offline menu tests (menu_anybuild_test links
// menu.cpp alone). Bind them from this module's own export table at publish time; unbound = the call is a no-op (0).
using LayerSetFn = int (*)(int, int, int, int, int, int, int, const void*, int, float);
inline LayerSetFn g_layerSet; inline void (*g_layerHide)(int); inline int (*g_layerLive)(void);
inline int (*g_fade)(int, int); inline int (*g_fadeAlpha)(void); inline int (*g_rushHud)(const N3RushHud*);
inline int (*g_noticeShow)(const char* const*, int, float); inline int (*g_noticeDone)(void);
inline bool BindOsd() {
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&BindOsd), &self) || !self)
        return false;
    g_layerSet = reinterpret_cast<LayerSetFn>(GetProcAddress(self, "Nioh3EngineFix_LayerSet"));
    g_layerHide = reinterpret_cast<void (*)(int)>(GetProcAddress(self, "Nioh3EngineFix_LayerHide"));
    g_layerLive = reinterpret_cast<int (*)(void)>(GetProcAddress(self, "Nioh3EngineFix_LayerLive"));
    g_fade = reinterpret_cast<int (*)(int, int)>(GetProcAddress(self, "Nioh3EngineFix_Fade"));
    g_fadeAlpha = reinterpret_cast<int (*)(void)>(GetProcAddress(self, "Nioh3EngineFix_FadeAlpha"));
    g_rushHud = reinterpret_cast<int (*)(const N3RushHud*)>(GetProcAddress(self, "Nioh3EngineFix_RushHud"));
    g_noticeShow = reinterpret_cast<int (*)(const char* const*, int, float)>(GetProcAddress(self, "Nioh3EngineFix_NoticeShow"));
    g_noticeDone = reinterpret_cast<int (*)(void)>(GetProcAddress(self, "Nioh3EngineFix_NoticeDone"));
    return g_layerSet && g_layerHide && g_layerLive && g_fade && g_fadeAlpha && g_rushHud && g_noticeShow && g_noticeDone;
}
inline int LayerSet(int id, int x, int y, int w, int h, int rw, int rh, const void* px, int stride, float a) { return g_layerSet ? g_layerSet(id, x, y, w, h, rw, rh, px, stride, a) : 0; }
inline void LayerHide(int id) { if (g_layerHide) g_layerHide(id); }
inline int LayerLive(void) { return g_layerLive ? g_layerLive() : 0; }
inline int Fade(int on, int ms) { return g_fade ? g_fade(on, ms) : 0; }
inline int FadeAlpha(void) { return g_fadeAlpha ? g_fadeAlpha() : -1; }
inline int Card(const N3RushHud* hud) { return g_rushHud ? g_rushHud(hud) : 0; }
inline int Toast(const char* text, uint32_t color, int ms) {
    menu::SetCoverNoticeEx(text, color, ms < 500 ? 500 : ms > 15000 ? 15000 : ms);
    return menu::Enabled() ? 1 : 0;
}
inline int NoticeShow(const char* const* lines, int n, float seconds) { return g_noticeShow ? g_noticeShow(lines, n, seconds) : 0; }
inline int NoticeDone(void) { return g_noticeDone ? g_noticeDone() : 0; }
inline int TipAllowed(void) { return menu::CoverTipAllowed() ? 1 : 0; }
inline const N3OverlayApi kOverlay = {
    N3_SVC_HDR(N3OverlayApi, N3_OVERLAY_VERSION),
    N3OV_CAP_LAYERS | N3OV_CAP_FADE | N3OV_CAP_NOTE | N3OV_CAP_LOADSCREEN | N3OV_CAP_CARD,
    0,
    LayerSet,
    LayerHide,
    LayerLive,
    Fade,
    FadeAlpha,
    Nioh3EngineFix_Note,
    Nioh3EngineFix_EntryTip,
    Nioh3EngineFix_LoadScreen,
    Card,
    Toast,
    NoticeShow,
    NoticeDone,
    TipAllowed,
};
inline const N3MenuStateApi kMenuState = {
    N3_SVC_HDR(N3MenuStateApi, N3_MENUSTATE_VERSION),
    N3MS_CAP_TAKE_ACTION | N3MS_CAP_REMOTE,
    0,
    Nioh3EngineFix_GameMenuGate,
    Nioh3EngineFix_OverlayHide,
    Nioh3EngineFix_MenuOpen,
    Nioh3EngineFix_MenuClose,
    Nioh3EngineFix_MaskGameButtons,
    menu::TakeMenuAction,
    menu::LastRightStick,
    menuremote::Get,
    menuremote::Set,
    menuremote::RepeatGate,
    menuremote::VirtualInput,
    menuinput::SwallowMessage,
    menuinput::ReportHeld,
    menuinput::ReportAnchorMs,
    menuinput::TipSkipAllowed,
    menuinput::LastRelease,
    menuinput::AnyDown,
    menuinput::InputTail,
};

// Both services to Core v4. false = no v4 Core (yet). Any thread; again with the same tables = nothing changes.
bool PublishNow(const Nioh3CoreApi* c) {
    if (!NIOH3_CORE_HAS_V4(c)) return false;
    const bool osdOk = BindOsd();
    if (!osdOk && menu::g_log) menu::g_log("TOOLS: overlay bodies not linked in this build: overlay calls are no-ops");
    const int a = c->svc_publish(N3_OVERLAY_SVC, N3_OVERLAY_VERSION, &kOverlay, (uint32_t)sizeof kOverlay, "EngineFix");
    const int b = c->svc_publish(N3_MENUSTATE_SVC, N3_MENUSTATE_VERSION, &kMenuState, (uint32_t)sizeof kMenuState, "EngineFix");
    if (b) menuremote::PublishLease(c);
    if (menu::g_log) menu::g_log("TOOLS: published overlay v%d (%s), menustate v%d (%s)", N3_OVERLAY_VERSION, a ? "ok" : "REFUSED",
                                 N3_MENUSTATE_VERSION, b ? "ok" : "REFUSED");
    return true;
}
// Core.dll can come up after EngineFix: retry for 2 minutes, then give up (an old v3 Core never gets v4).
inline DWORD WINAPI PublishThread(void*) {
    for (int i = 0; i < 240; ++i) {
        const Nioh3CoreApi* c = CoreApi();
        if (PublishNow(c)) return 0;
        if (c && i == 0 && menu::g_log) menu::g_log("TOOLS: Core v%u has no service registry yet; waiting for v4", c->version);
        Sleep(500);
    }
    if (menu::g_log) menu::g_log("TOOLS: no Core v4 after 2 min: overlay / menustate not published (other mods run without them)");
    return 0;
}
void Start() {
    static volatile LONG started = 0;
    if (InterlockedExchange(&started, 1)) return;
    if (HANDLE h = CreateThread(nullptr, 0, PublishThread, nullptr, 0, nullptr)) CloseHandle(h);
}
}  // namespace toolsvc
