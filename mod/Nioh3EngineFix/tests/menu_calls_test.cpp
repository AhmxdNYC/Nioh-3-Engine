// menu_calls_test.cpp - what Engine Fix asks the menu while the game runs (window keys, key times, report times, menu items by key,
// the install notice) goes through Core's services. The menu's real publishing side (mod/tools/menu/menu/menu_input_svc.h, menu_remote_svc.h)
// against the real reading side (common/menu_link.h), with stand-ins for the menu itself: the service missing, too old, late, there.
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/gamestate_abi.h"
#include "../../shared/abi/menustate_abi.h"
#include "../../input/holdkeygap.h"

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

static const Nioh3CoreApi* g_core;
static const Nioh3CoreApi* CoreApi() { return g_core; }

// ---- the menu, as far as the services call it ----
namespace menu {
static bool g_open, g_held, g_tip, g_enabled = true;
static unsigned long long g_anchor;
static int g_swallowed, g_sets, g_gets;
static bool SwallowMessage(const tagMSG* m) { g_swallowed += g_open; return g_open && m && m->message == WM_KEYDOWN; }
static bool ReportWindowHeld() { return g_held; }
static unsigned long long ReportAnchorMs() { return g_anchor; }
static bool CoverTipAllowed() { return g_tip; }
static int Remote(const char* key, int set, int value, char* reply, size_t n, unsigned) {
    ++(set ? g_sets : g_gets);
    snprintf(reply, n, "%s (value %d)", key, value);
    return g_enabled ? 0 : -3;
}
static int RemoteHudIds(const char*, char* reply, size_t n, unsigned) { snprintf(reply, n, "hud"); return 0; }
static int GameMenuRepeatGate() { return 0; }
static void SetKeyFilter(bool (*)(uint8_t*, bool)) {}
static void SetInputVirtual(bool (*)(int, unsigned)) {}
}  // namespace menu
#include "menu/menu_remote_svc.h"
#include "menu/menu_input_svc.h"
#include "../../common/menu_link.h"
#include "../src/install_notice.h"

// ---- a registry with Core's rules (abi/n3svc.h) ----
static const void *g_menuT, *g_overlayT, *g_gameT;
static volatile long g_gameUsers;
static int g_lease, g_leaseTaken;
static const void* SvcGet(const char* name, uint32_t minv, uint32_t* size) {
    const auto* h = static_cast<const N3SvcHeader*>(!strcmp(name, N3_MENUSTATE_SVC) ? g_menuT : !strcmp(name, N3_OVERLAY_SVC) ? g_overlayT : !strcmp(name, N3_GAMESTATE_SVC) ? g_gameT : nullptr);
    if (!h || h->version < minv) return nullptr;
    if (size) *size = h->size;
    return h;
}
static int Acquire(const char* name, const char*) { if (!strcmp(name, N3_GAMESTATE_SVC)) InterlockedIncrement(&g_gameUsers); return strcmp(name, N3_MENUSTATE_WRITE) ? 1 : (++g_leaseTaken, ++g_lease); }
static int Release(const char* name, const char*) { return strcmp(name, N3_MENUSTATE_WRITE) ? 0 : --g_lease; }
static int Refs(const char* name) { return strcmp(name, N3_MENUSTATE_WRITE) ? 0 : g_lease; }

static N3MenuStateApi MakeMenu() {
    N3MenuStateApi m = {N3_SVC_HDR(N3MenuStateApi, N3_MENUSTATE_VERSION)};
    m.menu_open = [] { return menu::g_open ? 1 : 0; };
    m.last_right_stick = [](int* x, int* y, uint64_t* at) { *x = *y = 0; *at = 1; };
    m.remote_get = menuremote::Get;
    m.remote_set = menuremote::Set;
    m.repeat_gate = menuremote::RepeatGate;
    m.virtual_input = menuremote::VirtualInput;
    m.swallow_message = menuinput::SwallowMessage;
    m.report_held = menuinput::ReportHeld;
    m.report_anchor_ms = menuinput::ReportAnchorMs;
    m.tip_skip_allowed = menuinput::TipSkipAllowed;
    m.last_release = menuinput::LastRelease;
    m.any_down = menuinput::AnyDown;
    m.input_tail = menuinput::InputTail;
    return m;
}

static std::vector<std::string> g_log;
static void Log(const char* f, ...) {
    char b[512];
    va_list a;
    va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    g_log.push_back(b);
}
static void Fresh() {
    auto& l = menulink::g_links;
    l.menu = nullptr; l.overlay = nullptr; l.game = nullptr; l.core = nullptr; l.log = &Log; l.saidMissing = false;
    g_menuT = g_overlayT = nullptr;
    menu::g_open = menu::g_held = menu::g_tip = false;
    menu::g_anchor = 0;
    menu::g_swallowed = menu::g_sets = menu::g_gets = g_lease = g_leaseTaken = 0;
    inputlog::Reset();
    g_log.clear();
}

static MSG Key() { MSG m{}; m.message = WM_KEYDOWN; m.wParam = VK_F10; return m; }
// A pad button pressed and let go, as the menu's pad hook reports it.
static void Tap() {
    inputlog::ObservePad(0, 0, 0, 0, 0, 0, 0, 0);
    inputlog::ObservePad(0, 0x1000, 0, 0, 0, 0, 0, 0);
}
static void LetGo() { inputlog::ObservePad(0, 0, 0, 0, 0, 0, 0, 0); }

// The menu is busy with all of it, and nobody (or an older menu) answers: the same answers as from a closed menu.
static void Unanswered() {
    menu::g_open = menu::g_held = menu::g_tip = true;
    Tap();
    CHECK(!menulink::ReportHeld() && !menulink::TipSkipAllowed());
    long long age = -7, held = -7;
    CHECK(!menulink::LastRelease(&age, &held) && age == -7 && held == -7);
    CHECK(!menulink::AnyDown());
    // HoldKeyGap: a tap whose count froze at 6 gets no extra time, so it cannot turn into a held attack
    const bool up = holdkeygap::StallKeyUp(false, true, menulink::AnyDown());
    CHECK(up && holdkeygap::NextHeldSec(0.1f, 6, 6, 0.016f, 0.016f, up, 0.05f) == 0.1f);
}

static void Missing(const Nioh3CoreApi* core) {
    Fresh();
    for (int i = 0; i < 300; ++i) menulink::Poll(core, i * 500ull);
    CHECK(g_log.size() == 1 && g_log[0].find("missing after 2 min: menustate overlay") != std::string::npos);
    Unanswered();
    char r[128] = "";
    CHECK(menulink::Remote("GF", 0, 0, r, sizeof r, 10) < 0 && !strcmp(r, "mod menu not available"));
    CHECK(menulink::Remote("GF", 1, 1, r, sizeof r, 10) < 0 && g_leaseTaken == 0 && menu::g_sets == 0);
    CHECK(menulink::Remote(nullptr, 0, 0, r, sizeof r, 10) < 0);
    CHECK(g_log.size() == 1);  // asking says nothing more
}

static void TooOld(const Nioh3CoreApi* core) {
    for (const uint32_t v : {3u, 4u, 5u}) {  // up to the stick, up to the test-tool part, and a v5 table with a hole
        Fresh();
        N3MenuStateApi m = MakeMenu();
        if (v == 3) m.hdr = {(uint32_t)offsetof(N3MenuStateApi, remote_get), 3};
        else if (v == 4) m.hdr = {(uint32_t)offsetof(N3MenuStateApi, swallow_message), 4};
        else m.any_down = nullptr;
        g_menuT = &m;
        for (int i = 0; i < 4; ++i) menulink::Poll(core, 0);
        CHECK(g_log.size() == 1 && g_log[0].find("too old") != std::string::npos);
        Unanswered();
        CHECK(menulink::MenuOpen() == 1);  // what it does give still counts
        char r[128] = "";
        CHECK((menulink::Remote("GF", 0, 0, r, sizeof r, 10) == 0) == (v >= 4));
        if (v == 3) CHECK(!strcmp(r, "the mod menu is too old for this"));
    }
}

static void Answered() {
    MSG k = Key();
    CHECK(!menulink::g_links.menu.load()->swallow_message(&k));  // menu closed
    menu::g_open = true;
    CHECK(menulink::g_links.menu.load()->swallow_message(&k) && menu::g_swallowed == 1);
    k.message = WM_MOUSEMOVE;
    CHECK(!menulink::g_links.menu.load()->swallow_message(&k));
    menu::g_open = false;
    CHECK(!menulink::ReportHeld() && !menulink::TipSkipAllowed());
    menu::g_held = menu::g_tip = true;
    menu::g_anchor = 0x1FFFFFFFFull;
    CHECK(menulink::ReportHeld() && menulink::TipSkipAllowed() && menulink::g_links.menu.load()->report_anchor_ms() == 0x1FFFFFFFFull);

    long long age = -1, held = -1, age2 = -1, held2 = -1;
    CHECK(menulink::LastRelease(&age, &held) == inputlog::LastRelease(&age2, &held2) && !menulink::AnyDown());  // Reset keeps the last release
    Tap();
    CHECK(menulink::AnyDown());
    LetGo();
    CHECK(!menulink::AnyDown());
    CHECK(menulink::LastRelease(&age, &held) && inputlog::LastRelease(&age2, &held2) && age >= 0 && age2 - age < 1000 && held == held2);
    CHECK(menulink::LastRelease(nullptr, nullptr));

    static char a[4096], b[4096];
    int n = -1;
    const int bytes = menulink::g_links.menu.load()->input_tail(a, sizeof a, 400, &n);
    CHECK(bytes == inputlog::WriteTail(b, sizeof b, 400) && !strcmp(a, b) && n == inputlog::Count() && n >= 2);
    CHECK(menulink::g_links.menu.load()->input_tail(a, sizeof a, 1, &n) > 0 && n == 1);
    CHECK(menulink::g_links.menu.load()->input_tail(nullptr, 0, 1, &n) == 0 && n == 0);

    char r[128] = "";
    CHECK(menulink::Remote("GF", 0, 0, r, sizeof r, 10) == 0 && menu::g_gets == 1 && g_leaseTaken == 0);
    CHECK(menulink::Remote("GF", 1, 7, r, sizeof r, 10) == 0 && !strcmp(r, "GF (value 7)") && menu::g_sets == 1);
    CHECK(g_leaseTaken == 1 && g_lease == 0);  // held for the write only
    menu::g_enabled = false;
    CHECK(menulink::Remote("GF", 1, 7, r, sizeof r, 10) == -3 && g_lease == 0);  // the menu's own refusal comes through
    menu::g_enabled = true;
}

static void PresentAndLate(const Nioh3CoreApi* core) {
    const N3MenuStateApi m = MakeMenu();
    Fresh();
    g_menuT = &m;
    menulink::Poll(core, 0);
    CHECK(g_log.empty());
    Answered();

    Fresh();
    for (int i = 0; i < 250; ++i) menulink::Poll(core, i * 500ull);
    Unanswered();
    menu::g_open = menu::g_held = menu::g_tip = false;
    menu::g_anchor = 0;
    inputlog::Reset();
    g_menuT = &m;
    menulink::Poll(core, 130000);
    CHECK(g_log.size() == 2 && g_log[1].find("found late") != std::string::npos);
    Answered();
}

// ---- the install notice ----
static int g_accept, g_shows, g_slept;
static int Show(const char* const* l, int n, float s) { CHECK(n == 2 && s == 30.0f && !strcmp(l[1], "b")); ++g_shows; return g_accept; }
static installnotice::End Notice(void (*tick)()) {
    static const char* const k[2] = {"a", "b"};
    g_slept = g_shows = 0;
    return installnotice::Queue(&menulink::NoticeBox, [&](DWORD) { ++g_slept; if (tick) tick(); }, k, 2, 30.0f);
}
static N3OverlayApi g_box = {N3_SVC_HDR(N3OverlayApi, N3_OVERLAY_VERSION)};
static void Notices(const Nioh3CoreApi* core) {
    using E = installnotice::End;
    g_box.notice_show = Show;
    g_box.notice_done = [] { return 0; };
    Fresh();
    CHECK(Notice(nullptr) == E::NoOverlay && g_slept == installnotice::kFindSteps && g_shows == 0);  // missing: ends
    g_accept = 1;
    CHECK(Notice([] { if (g_slept == 10) { g_overlayT = &g_box; menulink::Poll(g_core, 0); } }) == E::Queued && g_slept == 10 && g_shows == 1);  // late
    CHECK(Notice(nullptr) == E::Queued && g_slept == 0 && g_shows == 1);  // there
    g_accept = 0;
    CHECK(Notice([] { if (g_slept == 50) g_accept = 1; }) == E::Queued && g_slept == 50);  // another notice holds the box
    g_accept = 0;
    CHECK(Notice(nullptr) == E::Busy && g_slept == installnotice::kWaitSteps);
    Fresh();
    N3OverlayApi old = g_box;
    old.hdr = {(uint32_t)offsetof(N3OverlayApi, notice_show), 1};
    g_overlayT = &old;
    menulink::Poll(core, 0);
    CHECK(Notice(nullptr) == E::NoOverlay && g_slept == 0 && g_shows == 0);  // too old: no waiting
}

// The real start, as Engine Fix's worker calls it: nobody polls here. Core.dll comes up only after it, and the lookup thread finds
// all three services by itself. Last: the thread and Core.dll stay.
static void Started(const Nioh3CoreApi* core) {
    Fresh();
    static const N3MenuStateApi m = MakeMenu();
    static N3GameStateApi g = {N3_SVC_HDR(N3GameStateApi, N3_GAMESTATE_VERSION)};
    g_menuT = &m; g_overlayT = &g_box; g_gameT = &g;
    auto& l = menulink::g_links;
    CHECK(!GetModuleHandleW(L"Core.dll") && !l.started);
    menulink::Start(&Log);
    menulink::Start(&Log);  // every later caller: nothing more
    Sleep(200);
    CHECK(menulink::MenuOpen() == -1);
    const HMODULE c = LoadLibraryW(L"core\\Core.dll");
    const auto set = c ? reinterpret_cast<void (*)(const Nioh3CoreApi*)>(reinterpret_cast<void*>(GetProcAddress(c, "FakeCore_Set"))) : nullptr;
    CHECK(set != nullptr);
    if (!set) return;
    set(core);
    for (int i = 0; i < 200 && !(l.menu && l.overlay && l.game && g_gameUsers); ++i) Sleep(50);
    CHECK(l.menu == &m && l.overlay == &g_box && l.game == &g && l.core == core);
    if (!l.menu) return;
    Sleep(700);  // a second lookup thread would have asked again by now
    CHECK(g_gameUsers == 1 && g_log.empty() && menulink::MenuOpen() == 0);
    Answered();
}

int main() {
    Nioh3CoreApi core{};
    core.version = NIOH3_CORE_API_VERSION;
    core.size = sizeof core;
    core.svc_get = SvcGet; core.svc_acquire = Acquire; core.svc_release = Release; core.svc_refs = Refs;
    g_core = &core;
    Missing(&core);
    TooOld(&core);
    PresentAndLate(&core);
    Notices(&core);
    Started(&core);
    printf(g_fail ? "menu_calls_test: %d FAILED\n" : "menu_calls_test: ALL PASSED\n", g_fail);
    return g_fail != 0;
}
