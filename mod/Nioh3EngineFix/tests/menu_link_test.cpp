// menu_link_test.cpp - common/menu_link.h + perf/rebar_notice.h: Engine Fix's features ask the menu side through Core services.
// Each service present, missing, too old, late, and gone. No game, no window. Built twice by run_menu_link_test.py: the test, and with
// FAKE_CORE a Core.dll whose tables live inside it (a late Core, and an unload under a reader).
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../common/menu_link.h"
#include "../../perf/rebar_notice.h"

// what the publishers answer
static int g_gate, g_open, g_flags, g_refs;
static N3GameState g_state;
static int g_haveSample;
static int g_rx, g_ry;
static uint64_t g_at;
static int Gate() { return g_gate; }
static int Open() { return g_open; }
static void Stick(int* x, int* y, uint64_t* at) { *x = g_rx; *y = g_ry; *at = g_at; }
static uint32_t Caps() { return 0x1F; }
static int32_t Get(N3GameState* o) { *o = g_state; o->size = sizeof *o; return g_haveSample; }
static int32_t Flags() { return g_flags; }
static int Acquire(const char*, const char*) { return ++g_refs; }

static N3MenuStateApi MakeMenu() {
    N3MenuStateApi m = {N3_SVC_HDR(N3MenuStateApi, N3_MENUSTATE_VERSION)};
    m.game_menu_gate = Gate; m.menu_open = Open; m.last_right_stick = Stick;
    m.swallow_message = [](const void*) { return 0; };  // v5: menu_calls_test.cpp
    m.report_held = m.tip_skip_allowed = m.any_down = [] { return 0; };
    m.report_anchor_ms = [] { return uint64_t{0}; };
    m.last_release = [](int64_t*, int64_t*) { return 0; };
    m.input_tail = [](char*, int, int, int*) { return 0; };
    return m;
}
static N3GameStateApi MakeGame() {
    N3GameStateApi g = {N3_SVC_HDR(N3GameStateApi, N3_GAMESTATE_VERSION)};
    g.caps = Caps; g.get = Get; g.stop_flags = Flags;
    return g;
}
// a registry with Core's rules (abi/n3svc.h): null when absent or older than asked
static const void *g_menuT, *g_overlayT, *g_gameT;
static const void* SvcGet(const char* name, uint32_t minv, uint32_t* size) {
    const void* t = !strcmp(name, "menustate") ? g_menuT : !strcmp(name, "overlay") ? g_overlayT : !strcmp(name, "gamestate") ? g_gameT : nullptr;
    const auto* h = static_cast<const N3SvcHeader*>(t);
    if (!h || h->version < minv) return nullptr;
    if (size) *size = h->size;
    return t;
}
static Nioh3CoreApi MakeCore() {
    Nioh3CoreApi c{};
    c.version = NIOH3_CORE_API_VERSION;
    c.size = sizeof c;
    c.svc_get = SvcGet;
    c.svc_acquire = Acquire;
    return c;
}

#ifdef FAKE_CORE
extern "C" __declspec(dllexport) const Nioh3CoreApi* Nioh3Core_GetApi(uint32_t) {
    static N3MenuStateApi m = MakeMenu();
    static N3GameStateApi g = MakeGame();
    static N3OverlayApi o = {N3_SVC_HDR(N3OverlayApi, 1)};
    static Nioh3CoreApi c = MakeCore();
    g_menuT = &m; g_gameT = &g; g_overlayT = &o;
    g_open = 1; g_rx = 77; g_at = 5;
    return &c;
}
#else

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

static std::vector<std::string> g_log;
static void Log(const char* f, ...) {
    char b[512];
    va_list a;
    va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    g_log.push_back(b);
}
static bool Logged(const char* s) {
    int n = 0;
    for (const auto& l : g_log) n += l.find(s) != std::string::npos;
    return n == 1;  // said, and said once
}
static void Fresh() {
    auto& l = menulink::g_links;
    l.menu = nullptr; l.overlay = nullptr; l.game = nullptr; l.log = &Log; l.saidMissing = false;
    g_menuT = g_overlayT = g_gameT = nullptr;
    g_gate = g_open = g_flags = g_refs = g_haveSample = g_rx = g_ry = 0;
    g_at = 0;
    g_state = {};
    g_log.clear();
}
static void Sample(uint32_t on, uint32_t known, int reason) { g_haveSample = 1; g_state.on = on; g_state.known = known; g_state.reason = reason; }
static bool StickIs(int x, int y, uint64_t at) {
    int rx = 1, ry = 2;
    uint64_t t = 3;
    menulink::LastRightStick(&rx, &ry, &t);
    return rx == x && ry == y && t == at;
}

static void Present(const Nioh3CoreApi* core) {
    Fresh();
    const N3MenuStateApi m = MakeMenu();
    const N3GameStateApi g = MakeGame();
    N3OverlayApi o = {N3_SVC_HDR(N3OverlayApi, N3_OVERLAY_VERSION)};
    g_menuT = &m; g_gameT = &g; g_overlayT = &o;
    CHECK(menulink::Poll(core, 0));
    CHECK(menulink::Poll(core, 1000) && g_refs == 1);  // the service is held once
    CHECK(g_log.empty());
    // every combination of the game's signals: the same answer as the direct calls gave
    for (int i = 0; i < 32; ++i) {
        const bool menu = i & 1, stop = i & 2, load = i & 4, ctl = i & 8, mod = i & 16;
        const int reason = load ? 3 : menu ? 1 : stop ? 2 : 0, gate = ((menu || stop || ctl) ? 1 : 0) | (ctl ? 2 : 0);
        const bool before = mod || reason != 0 || (gate & 3) != 0;
        g_gate = (gate & 1) | (mod ? 2 : 0);  // Nioh3EngineFix_GameMenuGate
        g_open = mod;
        g_flags = (load ? N3GS_STOP_LOADING : 0) | (stop ? 0x8 : 0);
        Sample((menu ? N3GS_MENU : 0) | (stop ? N3GS_PAUSED : 0) | (load ? N3GS_LOADING : 0) | (ctl ? N3GS_CONTROL_OFF : 0), 0x7F, reason);
        CHECK(menulink::WarpOff() == before);
        CHECK(menulink::PauseReason() == reason);
        CHECK(menulink::MenuOpen() == (mod ? 1 : 0));
        if (!mod) {  // no menu side: the GameState tool alone gives the same answer
            menulink::g_links.menu = nullptr;
            CHECK(menulink::WarpOff() == before);
            menulink::g_links.menu = &m;
        }
    }
    g_rx = -32768; g_ry = 32767; g_at = 123456789012ull;
    CHECK(StickIs(-32768, 32767, 123456789012ull));
    // frames stopped at the start of a load: the sample still says "running", the live flag does not
    Sample(0, 0x7F, 0);
    g_flags = N3GS_STOP_LOADING;
    CHECK(menulink::PauseReason() == 3);
    // the publisher stops: its last stick keeps its time, so the caller's 200 ms rule drops it
    CHECK(StickIs(-32768, 32767, 123456789012ull));
}

static void Missing(const Nioh3CoreApi* core) {
    Fresh();
    for (int i = 0; i < 300; ++i) CHECK(!menulink::Poll(core, i * 500ull));
    CHECK(g_log.size() == 1 && Logged("missing after 2 min: menustate overlay gamestate"));
    CHECK(menulink::WarpOff());  // unknown: leave the picture alone
    CHECK(menulink::MenuOpen() == -1 && menulink::PauseReason() == -1 && StickIs(0, 0, 0));
    CHECK(!menulink::Poll(nullptr, 0));  // no Core at all
    // the tool is there but has no sample yet, then one it could not read fully
    const N3GameStateApi g = MakeGame();
    g_gameT = &g;
    g_flags = -1;
    menulink::Poll(core, 200000);
    CHECK(Logged(("gamestate v" + std::to_string(N3_GAMESTATE_VERSION) + " found late").c_str()));
    CHECK(menulink::WarpOff() && menulink::PauseReason() == -1);
    Sample(0, N3GS_PAUSED, N3GS_REASON_UNKNOWN);
    CHECK(menulink::WarpOff() && menulink::PauseReason() == -1);
    // the menu side alone: today's gate, loading aside
    Fresh();
    const N3MenuStateApi m = MakeMenu();
    g_menuT = &m;
    CHECK(!menulink::Poll(core, 0));
    CHECK(!menulink::WarpOff());
    g_gate = N3MS_GATE_MOD_MENU;
    CHECK(menulink::WarpOff() && menulink::PauseReason() == -1);
}

static void TooOld(const Nioh3CoreApi* core) {
    for (int shortTable = 0; shortTable < 2; ++shortTable) {  // a v2 table, and a v3 one whose publisher does not fill the field
        Fresh();
        N3MenuStateApi m = MakeMenu();
        if (shortTable) m.hdr = {(uint32_t)offsetof(N3MenuStateApi, last_right_stick), 2};  // the pointer behind the end is never used
        else m.last_right_stick = nullptr;
        g_rx = 5; g_at = 9;
        g_menuT = &m;
        for (int i = 0; i < 4; ++i) menulink::Poll(core, 0);
        CHECK(Logged("does not give the right stick"));
        CHECK(StickIs(0, 0, 0));
        g_open = 1; g_gate = 2;
        CHECK(menulink::MenuOpen() == 1 && menulink::WarpOff());  // its older fields still count
        g_open = g_gate = 0;
        CHECK(menulink::MenuOpen() == 0 && !menulink::WarpOff());
    }
}

// ---- the notice ----
static int g_accept, g_done, g_shows, g_slept;
static int Show(const char* const* l, int n, float s) { CHECK(n == 3 && s == 25.0f && !strcmp(l[0], "a")); ++g_shows; if (g_accept) g_done = 0; return g_accept; }
static int Done() { return g_done; }
static rebar::NoticeEnd Notice(void (*tick)()) {
    static const char* const k[3] = {"a", "b", "c"};
    g_slept = g_shows = 0;
    return rebar::ShowNotice(&menulink::NoticeBox, [&](DWORD ms) { CHECK(ms == 1000); ++g_slept; if (tick) tick(); }, k, 3, 25.0f);
}
static const Nioh3CoreApi* g_core;
static N3OverlayApi g_box = {N3_SVC_HDR(N3OverlayApi, N3_OVERLAY_VERSION)};
static void Notices(const Nioh3CoreApi* core) {
    using E = rebar::NoticeEnd;
    g_core = core;
    g_box.notice_show = Show; g_box.notice_done = Done;
    Fresh();
    CHECK(Notice(nullptr) == E::NoOverlay && g_slept == rebar::kFindS);  // missing: ends
    CHECK(Notice([] { if (g_slept == 10) { g_overlayT = &g_box; menulink::Poll(g_core, 0); g_accept = 1; } if (g_slept == 40) g_done = 1; }) == E::Seen);  // late
    CHECK(g_shows == 1 && g_slept == 40);
    g_accept = 1;
    CHECK(Notice([] { if (g_slept == 26) g_done = 1; }) == E::Seen && g_slept == 26 && g_shows == 1);  // present
    g_accept = 0; g_done = 0;  // another notice is on screen for 30 s, then ours
    CHECK(Notice([] { if (g_slept == 30) { g_done = 1; g_accept = 1; } if (g_slept == 60) g_done = 1; }) == E::Seen && g_shows == 2 && g_slept == 60);
    g_accept = 0; g_done = 0;
    CHECK(Notice(nullptr) == E::Busy && g_slept == rebar::kWaitS);  // the other one never ends
    g_accept = 1;
    CHECK(Notice(nullptr) == E::Unseen && g_slept == rebar::kWaitS);  // the overlay stopped after it took the notice
    Fresh();
    N3OverlayApi old = g_box;
    old.hdr = {(uint32_t)offsetof(N3OverlayApi, notice_show), 1};
    g_overlayT = &old;
    menulink::Poll(core, 0);
    CHECK(Notice(nullptr) == E::NoOverlay && g_slept == 0 && g_shows == 0);  // too old: no waiting
}

// The real lookup thread against a Core.dll that comes up later, then is unloaded while its tables are in use.
static void LateAndGone(const wchar_t* dll) {
    Fresh();
    menulink::Start(&Log);
    menulink::Start(&Log);
    Sleep(700);
    CHECK(menulink::MenuOpen() == -1 && menulink::WarpOff());
    HMODULE h = LoadLibraryW(dll);
    CHECK(h != nullptr);
    for (int i = 0; i < 100 && !(menulink::g_links.menu.load() && menulink::g_links.overlay.load() && menulink::g_links.game.load()); ++i) Sleep(50);
    CHECK(menulink::MenuOpen() == 1 && StickIs(77, 0, 5));
    Sleep(50);
    FreeLibrary(h);
    FreeLibrary(h);
    CHECK(GetModuleHandleW(L"Core.dll") != nullptr);
    CHECK(menulink::MenuOpen() == 1 && StickIs(77, 0, 5));
}

int wmain(int argc, wchar_t** argv) {
    const Nioh3CoreApi core = MakeCore();
    Present(&core);
    Missing(&core);
    TooOld(&core);
    Notices(&core);
    if (argc > 1) LateAndGone(argv[1]);
    else CHECK(!"path of the fake Core.dll missing");
    printf(g_fail ? "menu_link_test: %d FAILED\n" : "menu_link_test: ALL PASSED\n", g_fail);
    return g_fail != 0;
}
#endif
