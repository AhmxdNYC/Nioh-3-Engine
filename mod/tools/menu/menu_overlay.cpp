// menu_overlay.cpp - see menu_overlay.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/rush_hud_abi.h"
#include "../../overlay/menu_host.h"
#include "../../overlay/osd.h"
#include "menu.h"
#include "menu_overlay.h"

namespace menuoverlay {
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
    [] { return menu::OverlaysHidden(); },
    menu::LayerHidden,
    [](uint64_t swapchain, uint64_t generation) {
        g_cover = {};
        g_cover.id = menu::CoverDrawn(swapchain, generation);
        g_cover.submitted = cover_present::Valid(g_cover.id);
        g_cover.outermost = true;  // the tool draws in no other call, and never in a TEST one
    },
    [](uint64_t generation, int32_t result) { menu::CoverPresented(g_cover, generation, result); },
};

const menu::Overlay kOverlay = {
    osd::LayerSet, osd::LayerHide, osd::LayerLive, osd::Fade, osd::FadeAlpha, osd::RushHud,
    [](const char* const* lines, int n, float seconds) { return osd::ShowNotice(lines, n, seconds) ? 1 : 0; },
    [] { return osd::NoticeDone() ? 1 : 0; },
    osd::SetEfStatus,
    osd::PanelAt,
};

}  // namespace

void Bind() { menu::g_overlay = &kOverlay; }
const N3EfStatus* EfStatus() { return osd::EfStatus(); }

void Start(const StartInfo& in) {
    osd::StartupInfo si;
    si.core = in.core;
    si.menu = &kMenu;
    si.owner = in.owner;
    si.log = in.log;
    si.iniPath = in.iniPath;
    si.base = in.base;
    si.knownBuild = in.knownBuild;
    osd::Start(si);
}

}  // namespace menuoverlay
