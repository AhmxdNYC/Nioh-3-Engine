// ui.cpp - the one UI worker of Boss Match, hosted by the mod menu (Menu & Overlay).
// It publishes snapshots and takes actions; no Ui* method runs on Present. The mod menu is the only place these pages are drawn and
// the only owner of keys and pad: without it Boss Match has no pages (pipe / log only).
#include "common/addon.h"
#include "../../rematch_menu_bridge.h"
#include "../../n3engine/src/core_api.h"   // page.BossRush.Match (menu/pages_provider_impl.h)
#include "../../shared/abi/pages_abi.h"
#include "../../common/ef_svc.h"  // the menustate service (batch D)

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "../../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)

namespace addon {
namespace ui {
namespace {

std::atomic<bool> g_open{false};
std::atomic<bool> g_hostRequested{false};  // a mod menu attached to page.BossRush.Match

std::atomic<bool> g_gateReq{false};
void Toggle(bool open) {
    if (open == g_open.load()) return;
    if (open) rematch::UiOpen();
    g_open.store(open);
    Log("Menu %s", open ? "opened" : "closed");
}

void GateReqTick() {  // UI worker only: the end gate was used -> its page
    rematch::TitleWatchdog();
    if (!g_gateReq.exchange(false)) return;
    Toggle(true);
    rematch::UiGatePage();
    Log("Menu: end gate page opened");
}
#include "menu/menu_bridge_impl.h"
#include "menu/pages_provider_impl.h"  // page.BossRush.Match: Boss Matches as a Page Provider over the same session

// A mod menu is in this session: its Menu State service is published (Core), whoever draws it. It may take minutes to present first.
bool MenuHostThere() { return N3ToolGet(N3_MENUSTATE_SVC, 1, nullptr) != nullptr; }

}  // namespace

void HostedFightCommand(const char* row,char* reply,size_t n){BridgeTestFight(row,reply,n);}

bool GatePageReady() { return g_hostRequested.load(); }
bool OpenGatePage() {
    static std::atomic<ULONGLONG> last{0};
    if (!GatePageReady()) return false;  // nobody draws our pages yet: the game's own box stays
    const ULONGLONG now = GetTickCount64(), was = last.exchange(now);
    if (!g_open.load() && now - was >= 1500) g_gateReq.store(true);  // the game may ask again every frame
    return true;
}

bool Start() {
    g_hostedFightTest=IniInt(L"Remote",L"HostedFightTest",0)!=0;
    // B8 (audit M20): no [Menu] Overlay switch any more (it also removed the tabs Boss Rematch hosts): the Mods page entry is the only on/off
    rematch::UiSettingsPrepare();
    // One worker. The mod menu attaches to page.BossRush.Match at its first usable Present, never at load.
    if (!g_bridgeWake) g_bridgeWake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g_bridgeAvailable.store(true);
    PublishRematchPages();
    if (HANDLE th = CreateThread(nullptr, 0, HostedThread, nullptr, 0, nullptr)) {
        CloseHandle(th);
        Log("Menu: waiting for the mod menu%s", MenuHostThere() ? "" : " (no 'menustate' service: the Menu & Overlay tool is missing or off)");
        return true;
    }
    g_bridgeAvailable.store(false);
    Log("Menu: UI worker unavailable");
    return false;
}

}  // namespace ui
}  // namespace addon
