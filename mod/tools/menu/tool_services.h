// tool_services.h - the "overlay", "menustate", "codes", "reset" and "hudparts" services (shared/abi/overlay_abi.h, menustate_abi.h, codes_abi.h, reset_abi.h, hudparts_abi.h): any mod draws and asks through
// these tables. Published from Nioh3Mod_Init (menu_main.cpp); tools load before the mods, so every mod finds them in its own Init.
// Included at the end of menu.cpp (after the functions it points at).
#pragma once
#include <intrin.h>
#include "../../shared/abi/n3svc.h"
#include "../../shared/abi/overlay_abi.h"
#include "../../shared/abi/menustate_abi.h"
#include "text_clip.h"
#define N3CODES_CLIP textclip
#include "../../shared/codes_svc.h"  // codes: share codes of every mod
#include "../../shared/reset_svc.h"  // reset: "reset to defaults" of every mod
#include "hud_layout.h"  // hudparts: the place of every HUD part, and the page HUD layout
#include "menu/menu_remote_svc.h"  // menustate v4: the test-tool part
#include "menu/menu_input_svc.h"   // menustate v5: what the input hooks know

namespace toolsvc {
// The drawing (menu::g_overlay, menu.h); without it a call is a no-op.
inline int LayerSet(int id, int x, int y, int w, int h, int rw, int rh, const void* px, int stride, float a) {
    ovrule::LayerFrom(id, _ReturnAddress());
    const auto* o = menu::g_overlay;
    return o ? o->layer_set(id, x, y, w, h, rw, rh, px, stride, a) : 0;
}
inline void LayerHide(int id) { if (const auto* o = menu::g_overlay) o->layer_hide(id); }
inline int LayerLive(void) { const auto* o = menu::g_overlay; return o ? o->layer_live() : 0; }
inline int Fade(int on, int ms) { const auto* o = menu::g_overlay; return o ? o->fade(on, ms) : 0; }
inline int FadeAlpha(void) { const auto* o = menu::g_overlay; return o ? o->fade_alpha() : -1; }
inline int Card(const N3RushHud* hud) { ovrule::LayerFrom(N3OV_LAYER_RUSH, _ReturnAddress()); const auto* o = menu::g_overlay; return o ? o->card(hud) : 0; }
inline int Toast(const char* text, uint32_t color, int ms) {
    menu::SetCoverNoticeEx(text, color, ms < 500 ? 500 : ms > 15000 ? 15000 : ms);
    return menu::Enabled() ? 1 : 0;
}
inline int NoticeShow(const char* const* lines, int n, float seconds) { const auto* o = menu::g_overlay; return o ? o->notice_show(lines, n, seconds) : 0; }
inline int NoticeDone(void) { const auto* o = menu::g_overlay; return o ? o->notice_done() : 0; }
inline int EfStatus(const N3EfStatus* st) { const auto* o = menu::g_overlay; return o ? o->ef_status(st) : 0; }
inline int PanelAt(int i, int r[6]) { if (i == N3OV_PANEL_MENU) return menu::PanelRect(r); const auto* o = menu::g_overlay; return o && o->panel_at ? o->panel_at(i, r) : -1; }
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
    Note,
    EntryTip,
    LoadScreen,
    Card,
    Toast,
    NoticeShow,
    NoticeDone,
    TipAllowed,
    EfStatus,
    PanelAt,
};
inline const N3MenuStateApi kMenuState = {
    N3_SVC_HDR(N3MenuStateApi, N3_MENUSTATE_VERSION),
    N3MS_CAP_TAKE_ACTION | N3MS_CAP_REMOTE,
    0,
    GameMenuGate,
    OverlayHide,
    MenuOpen,
    MenuClose,
    MaskGameButtons,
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
    MaskButtonsAs,
    menu::OpenPage,
    menu::ButtonStyle,
};

// Overlay and menustate to Core v4, or none: Core takes nothing back (a table is valid for the session), so both names are looked up first.
// false = no v4 Core, or another module has one of the names.
bool PublishNow(const Nioh3CoreApi* c) {
    if (!NIOH3_CORE_HAS_V4(c)) return false;
    for (const char* name : {N3_OVERLAY_SVC, N3_MENUSTATE_SVC})
        if (c->svc_get(name, 0, nullptr)) {
            if (menu::g_log) menu::g_log("TOOLS: another module has published \"%s\": the menu publishes nothing", name);
            return false;
        }
    const int a = c->svc_publish(N3_OVERLAY_SVC, N3_OVERLAY_VERSION, &kOverlay, (uint32_t)sizeof kOverlay, "Menu");
    const int b = c->svc_publish(N3_MENUSTATE_SVC, N3_MENUSTATE_VERSION, &kMenuState, (uint32_t)sizeof kMenuState, "Menu");
    if (b) menuremote::PublishLease(c);
    if (menu::g_log) menu::g_log("TOOLS: published overlay v%d (%s), menustate v%d (%s)", N3_OVERLAY_VERSION, a ? "ok" : "REFUSED",
                                 N3_MENUSTATE_VERSION, b ? "ok" : "REFUSED");
    const int d = c->svc_publish(N3_CODES_SVC, N3_CODES_VERSION, &codesvc::kCodes, (uint32_t)sizeof codesvc::kCodes, "Menu");  // without it the mods show no code rows
    if (!menu::modtabs::g_read) menu::modtabs::ReadManifests();
    for (const auto& k : menu::modtabs::g_data.codes) {  // every kind a manifest names (Codes=), so that one pasted in the wrong place is named; its mod adds the real one later
        const N3CodeKind kind = {(uint32_t)sizeof(N3CodeKind), 1, k.id.c_str(), k.name.c_str(), k.where.c_str(), nullptr, nullptr};
        codesvc::kCodes.add(&kind);
    }
    if (menu::g_log) menu::g_log("TOOLS: published codes v%d (%s)", N3_CODES_VERSION, d ? "ok" : "REFUSED");
    const int r = c->svc_publish(N3_RESET_SVC, N3_RESET_VERSION, &resetsvc::kReset, (uint32_t)sizeof resetsvc::kReset, "Menu");  // without it the mods show no reset rows
    if (menu::g_log) menu::g_log("TOOLS: published reset v%d (%s)", N3_RESET_VERSION, r ? "ok" : "REFUSED");
    if (d) hudlay::Publish(c);
    return a && b;
}
}  // namespace toolsvc
