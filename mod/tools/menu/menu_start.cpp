// menu_start.cpp - see menu_start.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../../n3engine/src/core_api.h"  // before n3svc.h
#include "../../common/reports_client.h"
#include "sonypad.h"
#include "../../shared/ef_ctx_keys.h"
#include "controller_features_ini.h"
#include "inputlog.h"
#include "menu.h"
#include "menu/game_note.h"
#include "menu_overlay.h"
#include "menu_start.h"
#include "steam_text.h"
#include "updatecheck.h"

namespace toolsvc { bool PublishNow(const Nioh3CoreApi* c); }  // tool_services.h
namespace menustart {
namespace {

const Nioh3CoreApi* g_core;
const char* g_version;

// For the Reports tool: the input ring, and whether the menu is open (its freeze lines ask for that; no key = nobody can say).
void TellReports() {
    static int last = -1;
    reports::RegisterInput(inputlog::kReader.writeTail);
    const int open = menu::IsOpen() ? 1 : 0;
    if (open == last || !NIOH3_CORE_HAS_V4(g_core) || !g_core->ctx_set) return;
    g_core->ctx_set(N3CTX_EF_MENU_OPEN, last = open);
}
DWORD WINAPI Watch(LPVOID) {
    updatecheck::LaunchModForgeOnce();
    for (unsigned i = 1;; ++i) {
        Sleep(100);
        TellReports();
        if (i % 10) continue;
        updatecheck::Tick(g_version, &updatecheck::HttpsGet);
        gamenote::Take(menuoverlay::EfStatus(), updatecheck::SetGameNote);
    }
}

}  // namespace

bool PublishServices(const Nioh3CoreApi* core) {
    menuoverlay::Bind();
    return toolsvc::PublishNow(core);
}

void Start(const StartInfo& in) {
    g_core = in.core;
    g_version = in.version;
    menu::Host mh;
    mh.version = in.version;
    mh.log = in.log;
    mh.menuIniPath = in.menuIniPath;
    mh.base = in.base;
    mh.knownBuild = in.knownBuild;
    menu::Configure(mh);  // before the overlay, which asks menu::Enabled

    menuoverlay::StartInfo si;
    si.core = in.core;
    si.owner = in.owner;
    si.log = in.log;
    si.iniPath = in.menuIniPath;
    si.base = in.base;
    si.knownBuild = in.knownBuild;
    menuoverlay::Start(si);

    steamtext::Start(in.log, in.menuIniPath);  // the Report box: typing with a controller
    sonypad::StartInfo sp;  // no key of its own, it follows the menu (GitHub #223)
    sp.log = in.log;
    sp.base = reinterpret_cast<uintptr_t>(in.base);
    sp.menuOpen = [] { return menu::IsOpen(); };
    sp.owner = in.owner;
    if (ControllerFeaturesOn()) sonypad::Start(sp);
    updatecheck::Configure(in.menuIniPath);
    if (HANDLE h = CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr)) CloseHandle(h);
    else in.log("MENU: no thread for the update check: no update notice and no key presses in reports this time (error %lu)", GetLastError());
}

void Detach() { menu::ReleaseFreeze(); }

}  // namespace menustart
