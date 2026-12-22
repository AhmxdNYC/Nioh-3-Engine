// ef_overlay.cpp - see ef_overlay.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <string>
#include "../../n3engine/src/core_api.h"  // before n3svc.h
#include "../../shared/abi/efstatus_abi.h"
#include "../../shared/rush_hud_abi.h"
#include "../../overlay/menu_host.h"
#include "../../overlay/osd.h"
#include "ef_overlay.h"
#include "menu.h"

namespace efoverlay {
namespace {

cover_present::Ticket g_cover;  // the menu's cover in the frame drawn last; the Present tool's stages only

const osd::MenuHost kMenu = {
    menu::Enabled,
    menu::IsOpen,
    menu::Disable,
    menu::InstallInputHooks,
    menu::OnPresent,
    menu::Draw,
    menu::OpenHint,
    menu::GamePauseReason,
    menu::OverlaysHiddenForGameMenu,
    [](uint64_t swapchain, uint64_t generation) {
        g_cover = {};
        g_cover.id = menu::CoverDrawn(swapchain, generation);
        g_cover.submitted = cover_present::Valid(g_cover.id);
        g_cover.outermost = true;  // the tool draws in no other call, and never in a TEST one
    },
    [](uint64_t generation, int32_t result) { menu::CoverPresented(g_cover, generation, result); },
};

void PublishStatus(const StartInfo& in) {
    static std::string version, names;
    static N3EfStatus st = {N3_SVC_HDR(N3EfStatus, N3_EFSTATUS_VERSION)};
    if (st.mod_version) return;  // out already: readers hold the texts
    version = in.version ? in.version : "";
    names = in.skippedNames ? in.skippedNames : "";
    while (!names.empty() && names.back() == ' ') names.pop_back();
    st.mod_version = version.c_str();
    st.skipped_names = names.c_str();
    st.applied = in.applied;
    st.skipped = in.skipped;
    st.vrr = in.vrr ? 1 : 0;
    const bool ok = NIOH3_CORE_HAS_V4(in.core) && in.core->svc_publish &&
                    in.core->svc_publish(N3_EFSTATUS_SVC, N3_EFSTATUS_VERSION, &st, static_cast<uint32_t>(sizeof st), "EngineFix");
    if (!ok && in.log) in.log("TOOLS: efstatus not published: the startup popup says nothing about Engine Fix");
}

}  // namespace

void Start(const StartInfo& in) {
    PublishStatus(in);
    osd::StartupInfo si;
    si.core = in.core;
    si.menu = &kMenu;
    si.owner = "EngineFix";
    si.log = in.log;
    si.iniPath = in.iniPath;
    si.base = in.base;
    si.knownBuild = in.knownBuild;
    osd::Start(si);  // copies everything
}

}  // namespace efoverlay

// This module's own way to the overlay: tool_services.h and menu/modcharts.h look them up here, because the offline menu tests link the menu
// without the overlay. Every other mod uses the "overlay" service.
extern "C" {
__declspec(dllexport) int Nioh3EngineFix_Fade(int on, int ms) { return osd::Fade(on, ms); }
__declspec(dllexport) int Nioh3EngineFix_FadeAlpha(void) { return osd::FadeAlpha(); }
__declspec(dllexport) int Nioh3EngineFix_RushHud(const N3RushHud* hud) { return osd::RushHud(hud); }
__declspec(dllexport) int Nioh3EngineFix_NoticeShow(const char* const* lines, int n, float seconds) { return osd::ShowNotice(lines, n, seconds) ? 1 : 0; }
__declspec(dllexport) int Nioh3EngineFix_NoticeDone(void) { return osd::NoticeDone() ? 1 : 0; }
__declspec(dllexport) int Nioh3EngineFix_LayerSet(int id, int x, int y, int w, int h, int refW, int refH, const void* px, int stride, float alpha) {
    return osd::LayerSet(id, x, y, w, h, refW, refH, px, stride, alpha);
}
__declspec(dllexport) void Nioh3EngineFix_LayerHide(int id) { osd::LayerHide(id); }
__declspec(dllexport) int Nioh3EngineFix_LayerLive(void) { return osd::LayerLive(); }
}
