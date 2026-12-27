// of_dll_test.cpp - the built Nioh3Outfits.dll from start to finish with a fake Core, a fake GameState tool and a fake game
// (fake_game.h). No game, no Engine Fix. Every scenario runs in its own process, in its own folder (the DLL keeps one state, and its
// files sit beside the running exe):
//   of_dll_test <Nioh3Outfits.dll>
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include "../../common/tests/reset_fake.h"
#include <cstdarg>
#include <cstdio>
#include <string>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/gamestate_abi.h"
#include "../../shared/abi/overlay_abi.h"
#include "../../shared/abi/pages_abi.h"
#include "../../shared/loader_ctx.h"
#include "fake_game.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("  FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

// ---- fake Core ----
static volatile long g_flag = 1;
static const N3PageProvider* g_page[2];
static bool g_hasTool = true;
static int g_refs = 0, g_tickAdds = 0, g_tickState = 1;
static bool g_tickRefuse = false;
static void (*g_tick)(void*) = nullptr;
static volatile long* g_gate = nullptr;
static int64_t g_loaderDone = 0;
static bool g_form = false;
static uint32_t g_caps = N3GS_CAP_SEARCHED | N3GS_CAP_FLAGS | N3GS_CAP_MENU | N3GS_CAP_CONTROL;
static uint32_t g_on = 0, g_known = N3GS_MENU | N3GS_PAUSED | N3GS_CONTROL_OFF, g_age = 1;

static uint32_t GsCaps() { return g_caps; }
static int32_t GsGet(N3GameState* o) {
    N3GameState s{};
    s.size = o->size;
    s.known = g_known;
    s.on = g_on;
    s.samples = 5;
    s.age_ms = g_age;
    *o = s;
    return 1;
}
static const N3GameStateApi kGs = {N3_SVC_HDR(N3GameStateApi, N3_GAMESTATE_VERSION), GsCaps, GsGet, nullptr, nullptr, nullptr, nullptr, nullptr, [] { return (int32_t)g_form; }};

static void CLog(const char*, int, const char*, ...) {}
static uintptr_t CBase() { return (uintptr_t)game::img; }
static size_t CSize() { return game::IMG_N; }
static volatile long* CFlag(const char* n) { return strcmp(n, "Outfits") ? nullptr : &g_flag; }
static int CPublish(const char* n, uint32_t v, const void* t, uint32_t size, const char* owner) {
    const auto* p = static_cast<const N3PageProvider*>(t);
    CHECK(v == N3PAGES_VERSION && size == sizeof *p && p->hdr.size == size && p->hdr.version == v && !strcmp(owner, "Outfits"));
    if (!strcmp(n, "page.Outfits")) g_page[0] = p;
    if (!strcmp(n, "page.Outfits.Body")) g_page[1] = p;
    return 1;
}
static volatile LONG g_toasts = 0;
static volatile bool g_menuOn = true, g_hasMenu = true;
static std::string g_toast;
static int OvToast(const char* text, uint32_t, int ms) {
    CHECK(ms >= 500 && ms <= 15000);
    if (!g_menuOn) return 0;
    g_toast = text;
    InterlockedIncrement(&g_toasts);
    return 1;
}
static const void* CGet(const char* n, uint32_t, uint32_t* size) {
    if (!strcmp(n, N3_RESET_SVC)) { *size = sizeof(N3ResetApi); return fakereset::Api(); }
    if (!strcmp(n, N3_OVERLAY_SVC) && g_hasMenu) {
        static N3OverlayApi ov;
        ov.hdr = N3_SVC_HDR(N3OverlayApi, N3_OVERLAY_VERSION);
        ov.toast = &OvToast;
        *size = sizeof ov;
        return &ov;
    }
    if (strcmp(n, N3_GAMESTATE_SVC) || !g_hasTool) return nullptr;
    *size = sizeof kGs;
    return &kGs;
}
static int CAcquire(const char* n, const char*) { return strcmp(n, N3_GAMESTATE_SVC) ? -1 : ++g_refs; }
static int CRelease(const char* n, const char*) { return strcmp(n, N3_GAMESTATE_SVC) ? -1 : --g_refs; }
static int CTickAdd(int, void (*fn)(void*), void*, volatile long* gate, const char*) {
    ++g_tickAdds;
    if (g_tickRefuse) return 0;
    g_tick = fn;
    g_gate = gate;
    return 1;
}
static int CTickState() { return g_tickState; }
static int64_t CCtx(const char* k, int64_t def) { return !strcmp(k, N3CTX_LOADER_DONE) ? g_loaderDone : def; }

// ---- the menu host and the game loop ----
struct Page {
    const N3PageProvider* p = nullptr;
    uint64_t session = 0;
    N3PageSnapshotV4 s{};
    int Snap() {
        s = N3PageSnapshotV4{};
        s.v3.v2.size = sizeof s;
        s.v3.v2.version = N3PAGES_SNAPSHOT_VERSION_TALL;
        return p->copy_snapshot(session, &s.v3.v2, sizeof s);
    }
    int Do(uint32_t a) {  // the worker may hold the page for a moment: the host tries again next frame
        for (int i = 0; i < 200; ++i, Sleep(5)) {
            if (Snap() != N3PG_OK) continue;
            const int r = p->post(session, s.v3.v2.generation, a);
            if (r != N3PG_BUSY) { while (r == N3PG_OK && Snap() == N3PG_BUSY) Sleep(5); return r; }
        }
        return N3PG_BUSY;
    }
    std::string Sel() {
        for (uint32_t i = 0; i < s.row_count; ++i) {
            const N3PageRow& r = i < N3PAGES_MAX_ROWS ? s.v3.v2.rows[i] : s.more_rows[i - N3PAGES_MAX_ROWS];
            if (r.selected) return r.text;
        }
        return "";
    }
    bool Goto(const char* text) {
        while (Snap() == N3PG_BUSY) Sleep(5);
        for (int i = 0; i < 200; ++i) {
            const std::string at = Sel();
            if (!at.compare(0, strlen(text), text)) return true;
            if (!at.compare(0, 2, "+ ")) Do(N3PG_RIGHT);  // sections start closed
            Do(N3PG_DOWN);
        }
        return false;
    }
    std::string Toast() { while (Snap() == N3PG_BUSY) Sleep(5); return s.v3.v2.toast; }
};
static Page Open(int i) {
    Page p;
    p.p = g_page[i];
    CHECK(p.p && p.p->attach(9, &p.session) == N3PG_OK && p.Do(N3PG_OPEN) == N3PG_OK);
    return p;
}
static void Frames(int ms) {
    const ULONGLONG end = GetTickCount64() + ms;
    while (GetTickCount64() < end) {
        game::tickAt = GetTickCount64();
        if (g_tick && g_gate && *g_gate) g_tick(nullptr);
        Sleep(8);
    }
}
template <class F>
static bool Until(int ms, F f) {
    const ULONGLONG end = GetTickCount64() + ms;
    while (!f()) {
        if (GetTickCount64() > end) return false;
        Frames(20);
    }
    return true;
}
static std::string Dir() {
    char p[MAX_PATH];
    GetModuleFileNameA(nullptr, p, MAX_PATH);
    *strrchr(p, '\\') = 0;
    return p;
}
static std::string Read(const std::string& p) {
    std::string s;
    if (FILE* f = fopen(p.c_str(), "rb")) { char b[4096]; for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) s.append(b, n); fclose(f); }
    return s;
}
static void Write(const std::string& p, const std::string& t) {
    FILE* f = fopen(p.c_str(), "wb");
    CHECK(f);
    if (f) { fwrite(t.data(), 1, t.size(), f); fclose(f); }
}
static void (*g_setEnabled)(int) = nullptr;
static std::string g_dllLog;
static void Start(const char* dll, uint32_t version = NIOH3_CORE_API_VERSION) {
    static Nioh3CoreApi c;
    c.version = version;
    c.size = version >= 4 ? (uint32_t)sizeof c : (uint32_t)NIOH3_CORE_API_V3_SIZE;
    c.log = CLog; c.game_base = CBase; c.game_size = CSize; c.mod_flag = CFlag;
    if (version >= 4) {
        c.svc_publish = CPublish; c.svc_get = CGet; c.svc_acquire = CAcquire; c.svc_release = CRelease;
        c.tick_add = CTickAdd; c.tick_state = CTickState; c.ctx_get = CCtx;
    }
    HMODULE h = LoadLibraryA(dll);
    auto init = h ? (Nioh3Mod_Init_t)GetProcAddress(h, "Nioh3Mod_Init") : nullptr;
    g_setEnabled = h ? (void (*)(int))GetProcAddress(h, "Nioh3Mod_SetEnabled") : nullptr;
    CHECK(init && g_setEnabled);
    if (!init) exit(1);
    char p[MAX_PATH];
    GetModuleFileNameA(h, p, MAX_PATH);
    *strrchr(p, '\\') = 0;
    g_dllLog = std::string(p) + "\\Nioh3Outfits.log";
    CHECK(init(&c) == 7);
}
static bool Logged(const char* t) { return Read(g_dllLog).find(t) != std::string::npos; }
static std::string StatusFile() { return Dir() + "\\Mods\\Outfits\\overlay\\overlay-status.txt"; }
static void Status(const char* t) {  // what the loader writes at a game start
    for (const char* f : {"\\Mods", "\\Mods\\Outfits", "\\Mods\\Outfits\\overlay"}) CreateDirectoryA((Dir() + f).c_str(), nullptr);
    Write(StatusFile(), t);
}
static const char* const kActive = "active\tpackage\t5\tdinput8.dll 10.1.4\nactive\tmasks\t3\tdinput8.dll 10.1.4\n";
static void Lists() {  // Alice: head look 500h (item 100h), body look 501h (item 101h)
    Write(Dir() + "\\shrine-outfits.tsv", "outfit\talice\tAlice\tFM\tr\t\t0df9:00000500,2b2f:00000501\tlooks-checked\t\n");
    Status(kActive);
}

// ---- scenarios ----
static void Wear(const char* dll) {
    Lists();
    Start(dll);
    CHECK(g_page[0] && g_page[1]);
    CHECK(Until(5000, [] { return Logged("OUTFITS: ready"); }));  // found by itself: an outfit is on
    Page p = Open(0);
    Frames(300);
    CHECK(!g_tickAdds && !g_refs);  // nothing asked for yet: no tick, no sampling
    CHECK(p.Goto("Alice (2 pieces)") && p.Do(N3PG_ACCEPT) == N3PG_OK && p.Toast() == "Alice: on" && p.Sel() == "Alice (2 pieces)\tOn");
    CHECK(Until(8000, [] { return game::rebuilds >= 2; }));
    CHECK(game::Word(0, 0) == 0x100 && game::Word(1, 0) == 0x100 && game::Word(0, 1) == 0x101 && game::Word(1, 1) == 0x101 && !game::Word(0, 2));
    // the mod reads its clock once per tick, between the tick's begin and the rebuild: this holds however busy the PC is
    CHECK(game::rebuiltAt[1] - game::tickOf[0] >= outfits::kGapMs && game::rebuildThread == GetCurrentThreadId());  // paced, on the game's thread
    CHECK(Until(3000, [] { return Read(Dir() + "\\Nioh3Outfits.state").find("alice") != std::string::npos; }));
    CHECK(p.Toast() == "Alice Body: on" && p.Goto("Alice (2 pieces)\tOn"));
    CHECK(Until(3000, [] { return !*g_gate && !g_refs; }));  // done: the tick closes, the tool may rest
    CHECK(p.Goto("Alice - Head\tOn") && p.Do(N3PG_ACCEPT) == N3PG_OK && p.Sel() == "Alice - Head\tOff");  // off = the game's own look back
    CHECK(Until(8000, [] { return game::rebuilds == 3; }) && !game::Word(0, 0) && !game::Word(1, 0) && game::Word(0, 1) == 0x101);
    CHECK(p.Goto("Alice (2 pieces)\tOff") && p.Goto("Alice - Body\tOn") && p.Goto("Reset this page") && p.Do(N3PG_ACCEPT) == N3PG_OK);
    CHECK(Until(8000, [] { return game::rebuilds == 4; }) && !game::Word(0, 0) && !game::Word(1, 1));
    CHECK(p.Toast() == "Every outfit is off" && g_tickAdds == 1);
}

static void OtherSave(const char* dll) {  // the record says Alice, the loaded save decides what the page says
    Lists();
    const char* const rec = "v=2\nworn=alice\npiece=0df9:alice\npiece=2b2f:alice\n0:20=0:100\n0:21=0:101\n1:20=0:100\n1:21=0:101\n";
    Write(Dir() + "\\Nioh3Outfits.state", rec);  // the game was left without saving: nothing of it is in the save
    Start(dll);
    CHECK(Until(5000, [] { return Logged("OUTFITS: ready"); }));
    Page p = Open(0);
    CHECK(p.Goto("Alice (2 pieces)\tOff") && p.Goto("Alice - Head\tOff") && p.Goto("Alice - Body\tOff"));
    auto put = [](int set, int row, uint16_t v) { memcpy(game::save + game::kSaveOff + set * outfits::kSetStride + (outfits::kArmorLo + row) * 2, &v, 2); };
    for (int s = 0; s < 2; ++s) put(s, 0, 0x100), put(s, 1, 0x101);  // the save that has it
    CHECK(p.Goto("Alice (2 pieces)\tOn") && p.Goto("Alice - Head\tOn"));
    put(1, 0, 0x55);  // the head changed at the smith, one style
    CHECK(p.Goto("Alice (2 pieces)\tOff") && p.Goto("Alice - Head\tOff") && p.Goto("Alice - Body\tOn"));
    CHECK(Read(Dir() + "\\Nioh3Outfits.state") == rec && !game::rebuilds);  // looking changes nothing
    CHECK(p.Goto("Alice - Head\tOff") && p.Do(N3PG_ACCEPT) == N3PG_OK && p.Sel() == "Alice - Head\tOn");  // at once, while the change waits
    CHECK(Until(8000, [] { return game::rebuilds == 1; }) && game::Word(1, 0) == 0x100 && p.Goto("Alice - Head\tOn"));
    CHECK(p.Do(N3PG_ACCEPT) == N3PG_OK && Until(8000, [] { return game::rebuilds == 2; }) && !game::Word(0, 0) && game::Word(1, 0) == 0x55);  // off: each style's own
    CHECK(p.Goto("Alice - Head\tOff") && p.Goto("Alice - Body\tOn"));
}

static void Refuse(const char* dll) {
    Lists();
    Start(dll);
    CHECK(Until(5000, [] { return Logged("OUTFITS: ready"); }));
    Page p = Open(0);
    struct Case {
        const char* why;
        void (*set)(bool);
    };
    static const Case kCases[] = {
        {"close the game's menu first", [](bool b) { g_on = b ? N3GS_MENU : 0; }},
        {"close the game's menu first", [](bool b) { g_on = b ? N3GS_PAUSED : 0; }},
        {"close the game's menu first", [](bool b) { g_on = b ? N3GS_CONTROL_OFF : 0; }},
        {"close the game's menu first", [](bool b) { g_known = b ? N3GS_MENU | N3GS_PAUSED : N3GS_MENU | N3GS_PAUSED | N3GS_CONTROL_OFF; }},
        {"the game is paused", [](bool b) { g_age = b ? 5000 : 1; }},
        {"not while playing online", [](bool b) { game::net[0x1DC] = b; }},
        {"not while playing online", [](bool b) { game::mode[0x34] = b; }},
        {"not during a Soul Core transformation", [](bool b) { g_form = b; }},
        {"load your save first", [](bool b) { game::saveInner = b ? nullptr : game::save; }},
        {"load your save first", [](bool b) { void* c = b ? nullptr : (void*)game::chr; for (int o : {0x1338, 0x1360}) memcpy(game::playerTab + o, &c, 8); }},
        {"the last look change is still loading", [](bool b) { game::look[game::kLoading] = b; }},
        {"the last look change is still loading", [](bool b) { game::look[game::kPendingOff] = b; }},
    };
    CHECK(p.Goto("Alice - Head") && p.Do(N3PG_ACCEPT) == N3PG_OK);
    for (const Case& c : kCases) {
        c.set(true);
        for (int i = 0; i < 6; ++i) { c.set(true); Frames(200); }
        CHECK(!game::rebuilds && !game::Word(0, 0) && !game::Word(1, 0));
        const std::string t = p.Toast();
        if (t.find(c.why) == std::string::npos) printf("  \"%s\" instead of \"%s\"\n", t.c_str(), c.why), ++g_fail;
        c.set(false);
        Frames(60);
    }
    CHECK(Until(8000, [] { return game::rebuilds == 1; }) && game::Word(0, 0) == 0x100);  // it waited, and now it is safe
}

static void Partners(const char* dll) {
    Lists();
    g_hasTool = false;  // GameState is not installed (or not started yet)
    Start(dll);
    Page p = Open(0);
    CHECK(p.Goto("Alice - Body") && p.Do(N3PG_ACCEPT) == N3PG_OK && p.Toast().find("GameState tool") != std::string::npos);
    CHECK(p.Goto("Reset this page") && p.Do(N3PG_ACCEPT) == N3PG_OK);
    Frames(1200);  // needs no table, so it was queued: the worker gives it up
    CHECK(p.Toast().find("GameState tool") != std::string::npos && !g_tickAdds && !game::rebuilds);
    CHECK(!Logged("GameState tool is missing"));  // the loader is still at it: it may come
    g_loaderDone = 1;
    CHECK(Until(3000, [] { return Logged("GameState tool is missing"); }));
    Frames(1200);
    const std::string log = Read(g_dllLog);
    CHECK(log.find("GameState tool is missing") == log.rfind("GameState tool is missing"));  // once
    g_hasTool = true;  // it comes up later; its search still runs for a while
    const uint32_t all = g_caps;
    g_caps = 0;
    Frames(1300);
    CHECK(p.Goto("Alice - Body") && p.Do(N3PG_ACCEPT) == N3PG_OK && p.Toast().find("Still getting ready") != std::string::npos && !g_tickAdds);
    g_caps = all;
    CHECK(Until(5000, [] { return Logged("OUTFITS: ready"); }));
    Frames(200);
    g_tickRefuse = true;  // Core has no game-thread tick here
    CHECK(p.Do(N3PG_ACCEPT) == N3PG_OK && Until(3000, [&] { return p.Toast().find("no game-thread hook") != std::string::npos; }));
    g_tickRefuse = false;
    g_tickState = -1;
    CHECK(p.Do(N3PG_ACCEPT) == N3PG_OK && Until(3000, [&] { return p.Toast().find("no game-thread hook") != std::string::npos; }) && !game::rebuilds);
    g_tickState = 1;
    CHECK(p.Do(N3PG_ACCEPT) == N3PG_OK && Until(8000, [] { return game::rebuilds == 1; }) && game::Word(1, 1) == 0x101);
}

static void OldCore(const char* dll) {
    Lists();
    Start(dll, 3);
    Frames(700);
    CHECK(!g_page[0] && !g_page[1] && !g_tickAdds && Logged("no Core v4") && !Logged("OUTFITS: ready"));
}

static void OtherGame(const char* dll) {  // a game version where one site is gone: nothing is offered, nothing is written
    Lists();
    memset(game::img + game::BUSY, 0xCC, 0x40);
    Start(dll);
    CHECK(Until(5000, [] { return Logged("not available on this game version"); }));
    Page p = Open(0);
    CHECK(p.Goto("Alice - Body") && p.Do(N3PG_ACCEPT) == N3PG_OK && p.Toast().find("Can't show Alice") == 0);
    CHECK(p.Goto("Reset this page") && p.Do(N3PG_ACCEPT) == N3PG_OK && Until(3000, [&] { return p.Toast() == "Outfits are not available on this game version"; }));
    CHECK(!g_tickAdds && !g_refs && !game::rebuilds);
}

static void OtherMenus(const char* dll) {  // the tool did not find the game's menu state: the same
    Lists();
    g_caps &= ~N3GS_CAP_CONTROL;
    Start(dll);
    CHECK(Until(5000, [] { return Logged("menu state was not found"); }));
    Page p = Open(0);
    CHECK(p.Goto("Reset this page") && p.Do(N3PG_ACCEPT) == N3PG_OK && Until(3000, [&] { return p.Toast() == "Outfits are not available on this game version"; }));
    CHECK(!g_tickAdds && !game::rebuilds && !Logged("OUTFITS: ready"));
}

static void OffOn(const char* dll) {
    Lists();
    g_flag = 0;  // off from the start: the pages answer nothing and the game is not looked at
    Start(dll);
    Frames(1200);
    CHECK(!Logged("OUTFITS: ready") && !g_tickAdds);
    uint64_t s = 0;
    CHECK(g_page[0]->attach(9, &s) == N3PG_OK && g_page[0]->post(s, 1, N3PG_OPEN) == N3PG_UNAVAILABLE);
    CHECK(g_page[0]->detach(s) == N3PG_OK);
    g_flag = 1;
    g_setEnabled(1);
    CHECK(Until(5000, [] { return Logged("OUTFITS: ready"); }));
    Page p = Open(0);
    g_on = N3GS_MENU;  // a pick waits for the game's menu to close ...
    CHECK(p.Goto("Alice (2 pieces)") && p.Do(N3PG_ACCEPT) == N3PG_OK);
    CHECK(Until(3000, [] { return g_gate && *g_gate && g_refs == 1; }));
    Frames(600);
    g_flag = 0;        // ... and the mod is turned off: it never happens
    g_on = 0;
    g_setEnabled(0);
    CHECK(Until(3000, [] { return !*g_gate && !g_refs; }));
    Frames(2500);
    CHECK(!game::rebuilds && !game::Word(0, 0) && p.p->post(p.session, p.s.v3.v2.generation, N3PG_DOWN) == N3PG_UNAVAILABLE);
    g_flag = 1;
    g_setEnabled(1);
    Frames(2500);
    CHECK(!game::rebuilds);  // turning it on again does not bring the old pick back
    CHECK(p.Do(N3PG_OPEN) == N3PG_OK && p.Goto("Alice - Head") && p.Do(N3PG_ACCEPT) == N3PG_OK && Until(8000, [] { return game::rebuilds == 1; }));
}

static void Body(const char* dll) {
    const std::string dir = Dir(), json = dir + "\\shrine-skins\\m\\skin.json";
    CreateDirectoryA((dir + "\\shrine-skins").c_str(), nullptr);
    CreateDirectoryA((dir + "\\shrine-skins\\m").c_str(), nullptr);
    Write(dir + "\\shrine-outfit-body.tsv", "v\t1\nregion\thands\tHands\tArms\t00000005\nskin\tm\tAlice\t00000000\t00000000\t00000000\t00000000\n"
                                            "op\tm\t0\taaaa0001\t00000000\t00000000\nrow\t0\taaaa0001\t00000010\t00000010\n");
    Status(kActive);
    Write(json, "{\"slug\":\"m\",\"note\":\"mine\",\"bodyHide\":5,\"bodyShow\":0}");  // changed in Mod Forge since the last bake
    Start(dll);
    CHECK(Until(12000, [] { return game::Mask(0) == 0x15; }) && game::rebuilds == 1);  // applied by itself once it is safe
    Page p = Open(1);
    CHECK(p.Goto("Hands\tOff") && p.Do(N3PG_RIGHT) == N3PG_OK && p.Sel() == "Hands\tOn");
    CHECK(Read(json).find("\"bodyHide\":0") != std::string::npos && Read(json).find("\"note\":\"mine\"") != std::string::npos);
    CHECK(Until(8000, [] { return game::rebuilds == 2; }) && game::Mask(0) == 0x10);
    Write(json, "{\"slug\":\"m\",\"note\":\"mine\",\"bodyHide\":5,\"bodyShow\":0 }");  // Mod Forge saves it while the game runs
    CHECK(Until(8000, [] { return game::Mask(0) == 0x15; }) && Logged("changed by Mod Forge"));
    game::SetMask(0, 0xAAAA0001u, 0x10);  // a loading screen brings the baked table back
    CHECK(Until(12000, [] { return game::Mask(0) == 0x15; }));
    Frames(1000);
    const long n = game::rebuilds;
    game::SetMask(0, 0xBBBB0001u, 0x77);  // another table (a game patch, another mask mod): never written
    CHECK(p.Goto("Hands") && p.Do(N3PG_ACCEPT) == N3PG_OK);
    CHECK(Until(8000, [&] { return p.Toast().find("is not what Mod Forge baked") != std::string::npos; }));
    CHECK(game::Mask(0) == 0x77 && game::rebuilds == n);
}

static void Hidden(const char* dll) {  // on in Mod Forge, but this game start could not show them
    static const char* const kSays = "Not shown in the game, open Mod Forge once";
    Lists();
    Write(Dir() + "\\shrine-outfit-body.tsv", "v\t1\nregion\thands\tHands\tArms\t00000005\nskin\tm\tAlice\t00000000\t00000000\t00000000\t00000000\n"
                                            "op\tm\t0\taaaa0001\t00000000\t00000000\nrow\t0\taaaa0001\t00000010\t00000010\n");
    Status("off\tpackage\tstale\tpackage\\root.rdb changed. Open Mod Forge once\r\nactive\tmasks\t3\tx\r\n");
    Start(dll);
    CHECK(Until(5000, [] { return Logged("1 outfit(s) on in Mod Forge are not shown in the game: the game's files changed (a game update)"); }));
    Page p = Open(0);
    CHECK(p.Goto(kSays) && std::string(p.s.v3.v2.footer).find("a game update") != std::string::npos && std::string(p.s.v3.v2.footer).find("Close Nioh 3") != std::string::npos);
    CHECK(!p.Goto("Alice") && !p.Goto("Reset this page"));  // nothing to wear, nothing worn
    Page b = Open(1);
    CHECK(b.Goto(kSays));
    DeleteFileA(StatusFile().c_str());  // a new install: nothing was built yet
    CHECK(p.Goto(kSays) && p.Do(N3PG_ACCEPT) == N3PG_OK && p.Sel().find(kSays) == 0 && std::string(p.s.v3.v2.footer).find("not built") != std::string::npos);
    DeleteFileA((Dir() + "\\shrine-outfits.tsv").c_str());  // the uninstaller took the list too: the way out is still on the page
    CHECK(p.Do(N3PG_ACCEPT) == N3PG_OK && p.Goto("No outfits - turn one on in Mod Forge"));
    CHECK((std::string(p.s.v3.v2.footer) + p.s.v3.v2.toast).find("open Mod Forge once") != std::string::npos);
    Lists();
    CHECK(p.Do(N3PG_ACCEPT) == N3PG_OK && p.Goto("Alice (2 pieces)") && b.Do(N3PG_ACCEPT) == N3PG_OK && b.Goto("Hands"));
    CHECK(Until(5000, [] { return Logged("OUTFITS: ready"); }));
    CHECK(p.Goto("Alice - Head") && p.Do(N3PG_ACCEPT) == N3PG_OK && Until(8000, [] { return game::Word(0, 0) == 0x100 && game::rebuilds >= 1; }));
    Frames(800);
    Status("active\tpackage\t5\tx\noff\tmasks\tloader\tx\n");  // only the body masks are off
    CHECK(p.Do(N3PG_OPEN) == N3PG_OK && p.Goto("Alice (2 pieces)") && b.Do(N3PG_OPEN) == N3PG_OK && b.Goto(kSays));
    Status("off\t*\tlist\tx\n");
    CHECK(p.Do(N3PG_OPEN) == N3PG_OK && p.Goto(kSays) && p.Goto("Reset this page") && p.Do(N3PG_ACCEPT) == N3PG_OK);  // what is worn can still be taken off
    CHECK(Until(8000, [] { return !game::Word(0, 0) && !game::Word(1, 0); }));
}

// ---- the message after a game update ----
static const char* const kNote = "Some outfit parts are off since the game update. Close the game and open Mod Forge once.";
static void BodyPlan(const char* baked) {  // the outfit hides something (baked != 10h) or nothing
    Write(Dir() + "\\shrine-outfit-body.tsv", std::string("v\t1\nregion\thands\tHands\tArms\t00000005\nskin\tm\tAlice\t00000000\t00000000\t00000000\t00000000\n"
                                              "op\tm\t0\taaaa0001\t") + (strcmp(baked, "00000010") ? "00000005" : "00000000") + "\t00000000\nrow\t0\taaaa0001\t00000010\t" + baked + "\n");
}
static void ShowPlayer(bool on) {
    void* c = on ? game::chr : nullptr;
    for (int o : {0x1338, 0x1360}) memcpy(game::playerTab + o, &c, 8);
}
static void NoteOnce() {
    Frames(4000);
    CHECK(!g_toasts);  // title screen: not yet
    ShowPlayer(true);
    Frames(1500);
    CHECK(!g_toasts);  // the character just appeared
    CHECK(Until(8000, [] { return g_toasts == 1; }) && g_toast == kNote);
    ShowPlayer(false);  // a loading screen, then turned off and on: not again
    Frames(1500);
    ShowPlayer(true);
    g_flag = 0;
    Frames(1200);
    g_flag = 1;
    Frames(5000);
    CHECK(g_toasts == 1);
}
static void NoteBody(const char* dll) {
    Lists();
    BodyPlan("00000015");
    Status("active\tpackage\t5\tx\noff\tmasks\tstale\tthe game's archive changed\n");
    ShowPlayer(false);
    Start(dll);
    NoteOnce();
    CHECK(!game::rebuilds && game::Mask(0) == 0x10);
}
static void NoteOutfits(const char* dll) {
    Lists();
    Status("off\tpackage\tstale\tx\n");
    ShowPlayer(false);
    Start(dll);
    NoteOnce();
}
static void NoteMenuOff(const char* dll) {  // the menu refuses it: it comes once the menu is on
    Lists();
    Status("off\tpackage\tstale\tx\n");
    g_menuOn = false;
    Start(dll);
    Frames(6000);
    CHECK(!g_toasts);
    g_menuOn = true;
    CHECK(Until(5000, [] { return g_toasts == 1; }));
}
static void NoteNone(const char* dll, const char* status, const char* baked, bool list) {
    Lists();
    if (!list) DeleteFileA((Dir() + "\\shrine-outfits.tsv").c_str());
    BodyPlan(baked);
    Status(status);
    Start(dll);
    Frames(7000);
    CHECK(!g_toasts);
}
static void NoteActive(const char* dll) { NoteNone(dll, kActive, "00000015", true); }
static void NoteLoader(const char* dll) { NoteNone(dll, "active\tpackage\t5\tx\noff\tmasks\tloader\tx\n", "00000015", true); }
static void NoteSame(const char* dll) { NoteNone(dll, "active\tpackage\t5\tx\noff\tmasks\tstale\tx\n", "00000010", true); }  // no body part changes
static void NoteNoOutfit(const char* dll) { NoteNone(dll, "off\tpackage\tstale\tx\n", "00000010", false); }

// ---- show on any armor ----
static std::string Ini() { return Dir() + "\\Nioh3Outfits.ini"; }
// Alice: head, body. Eve: body, legs (items 21, 24), on a woman only.
static void TwoLists() {
    Lists();
    Write(Dir() + "\\shrine-outfits.tsv", "outfit\talice\tAlice\tFM\tr\t\t0df9:00000500,2b2f:00000501\tlooks-checked\t\n"
                                          "outfit\teve\tEve\tF\tr\t\t2b2f:00000515,09a9:00000518\tlooks-checked\t\n");
}
static void SetSex(int female) { memcpy(game::chr + game::kSexOff, &female, 4); }
static bool Shows(uint16_t head, uint16_t body, uint16_t legs) {  // in both styles; the other slots are never ours
    for (int s = 0; s < 2; ++s)
        if (game::Shown(s, 0) != head || game::Shown(s, 1) != body || game::Shown(s, 4) != legs || game::Shown(s, 2) || game::Shown(s, 3)) return false;
    return true;
}
static void Any(const char* dll) {
    TwoLists();
    SetSex(1);
    Start(dll);
    CHECK(Until(5000, [] { return Logged("OUTFITS: ready"); }));
    Page p = Open(0);
    // the switch off: a pick goes into the save, as ever, and no code of the game is changed
    uint8_t code[game::TEXT_N];
    memcpy(code, game::img + game::TEXT, sizeof code);
    const uint16_t own = 0x777;  // another word of the player's own: never touched
    memcpy(game::save + game::kSaveOff + 2 * 5, &own, 2);
    CHECK(p.Goto("- Head") || p.Goto("+ Head"));
    p.Do(N3PG_RIGHT);
    CHECK(p.Goto("Alice - Head") && p.Do(N3PG_ACCEPT) == N3PG_OK && Until(8000, [] { return game::rebuilds == 1; }));
    CHECK(game::Word(0, 0) == 0x100 && Shows(0x100, 0, 0) && !memcmp(code, game::img + game::TEXT, sizeof code));
    uint8_t save[sizeof game::save];
    memcpy(save, game::save, sizeof save);
    auto same = [&] { return !memcmp(save, game::save, sizeof save); };
    // on: every outfit of the list shows, the first one wins a slot both have; the save keeps every byte
    CHECK(p.Goto("Show on any armor\tOff") && p.Do(N3PG_ACCEPT) == N3PG_OK && p.Sel() == "Show on any armor\tOn");
    CHECK(Read(Ini()).find("AnyArmor=1") != std::string::npos);
    CHECK(Until(8000, [] { return game::rebuilds == 2; }) && Shows(0x100, 0x101, 0x118) && same());
    CHECK(p.Toast() == "Shown on any armor: Head, Body, Legs" && game::rebuildThread == GetCurrentThreadId());
    CHECK(p.Goto("Alice (2 pieces)\tOn") && p.Goto("Eve (2 pieces)\tOff"));
    Frames(1500);
    CHECK(game::rebuilds == 2 && !*g_gate && !g_refs);  // right the first time, nothing keeps asking
    // two outfits on one slot: the one turned on
    CHECK(p.Do(N3PG_ACCEPT) == N3PG_OK && p.Toast() == "Eve: on. Turned off: Alice (Body)" && p.Sel() == "Eve (2 pieces)\tOn");
    CHECK(Until(8000, [] { return game::rebuilds == 3; }) && Shows(0x100, 0x115, 0x118) && same());
    // the player changes armor or style, loads, dies: the game dresses him again
    game::Dress();
    CHECK(Shows(0x100, 0x115, 0x118) && game::rebuilds == 3 && same());
    // the character viewer's own figure of him
    CHECK(game::OpenViewer(0) == 0x100 && game::OpenViewer(1) == 0x115 && game::OpenViewer(4) == 0x118 && !game::OpenViewer(2) && same());
    CHECK(Until(3000, [] { return Logged("first look in the character viewer: "); }));
    // off for one outfit: also the head that an earlier pick left in the save shows the equipped armor, and the save keeps it
    CHECK(p.Goto("Reset this page") && p.Do(N3PG_ACCEPT) == N3PG_OK && Until(8000, [] { return game::rebuilds == 4; }) && Shows(0, 0, 0) && same());
    CHECK(p.Goto("Alice (2 pieces)\tOff") && p.Do(N3PG_ACCEPT) == N3PG_OK && Until(8000, [] { return game::rebuilds == 5; }) && Shows(0x100, 0x101, 0) && same());
    CHECK(Until(3000, [] { return Read(Dir() + "\\Nioh3Outfits.state").find("any=2b2f:alice") != std::string::npos; }));
    CHECK(p.Goto("Eve (2 pieces)") && p.Do(N3PG_ACCEPT) == N3PG_OK && Until(8000, [] { return game::rebuilds == 6; }) && Shows(0x100, 0x115, 0x118));
    // a man: nothing of Eve, and the menu says why
    SetSex(0);
    game::Dress();
    CHECK(Shows(0x100, 0x101, 0) && same());
    Frames(1200);
    CHECK(p.Goto("Eve (2 pieces)\tOff") && p.Do(N3PG_ACCEPT) == N3PG_OK && p.Toast().find("made for female characters") != std::string::npos);
    SetSex(1);
    game::Dress();
    CHECK(Shows(0x100, 0x115, 0x118));
    // online: the game's own look, and ours again afterwards without a press
    game::net[0x1DC] = 1;
    game::Dress();
    CHECK(Shows(0x100, 0, 0) && !game::OpenViewer(1));
    const long before = game::rebuilds;
    Frames(1500);
    CHECK(game::rebuilds == before);
    game::net[0x1DC] = 0;
    CHECK(Until(8000, [&] { return game::rebuilds == before + 1; }) && Shows(0x100, 0x115, 0x118));
    // a character that is not the player's own is left alone: his component does not point back
    static uint8_t other[sizeof game::comp];
    memcpy(other, game::comp, sizeof other);
    reinterpret_cast<void (*)(void*)>(game::img + game::FILL)(other);
    uint16_t w;
    memcpy(&w, other + game::kBlockOff + game::kWordsOff + (outfits::kArmorLo + 1) * 2, 2);
    CHECK(w == 0);
    // Mod Forge turns it off in the file: everything as before the switch
    Write(Ini(), "[Outfits]\nAnyArmor=0 \n");
    CHECK(Until(8000, [&] { return game::rebuilds == before + 2; }) && Shows(0x100, 0, 0) && same());
    CHECK(p.Goto("Show on any armor\tOff") && p.Goto("Alice - Head\tOn"));
    // back on: the choices are kept; the mod off: nothing of ours
    CHECK(p.Goto("Show on any armor") && p.Do(N3PG_ACCEPT) == N3PG_OK && Until(8000, [&] { return game::rebuilds == before + 3; }) && Shows(0x100, 0x115, 0x118));
    g_flag = 0;
    g_setEnabled(0);
    game::Dress();
    CHECK(Shows(0x100, 0, 0) && !game::OpenViewer(1) && same());
}
static void AnyBoot(const char* dll) {  // on from the start: the first look is right, no second one is made
    TwoLists();
    SetSex(1);
    Write(Ini(), "[Outfits]\nAnyArmor=1\n");
    Write(Dir() + "\\Nioh3Outfits.state", "v=2\nworn=\nany=2b2f:eve\nany=09a9:-\n");
    void* none = nullptr;
    for (int o : {0x1338, 0x1360}) memcpy(game::playerTab + o, &none, 8);
    void* chr = game::chr;
    game::noPlayer = true;
    Start(dll);
    CHECK(Until(8000, [] { return Logged("body=0101/0115"); }));
    Frames(600);
    game::noPlayer = false;
    for (int o : {0x1338, 0x1360}) memcpy(game::playerTab + o, &chr, 8);
    game::Dress();
    Frames(1500);
    CHECK(Shows(0x100, 0x115, 0) && !game::rebuilds && !game::Word(0, 0));
    CHECK(Logged("first look of the player since the start: 4 words are ours"));
}
static void AnyNoViewer(const char* dll) {  // a game version without the viewer's place: only its figure stays plain
    TwoLists();
    SetSex(1);
    Write(Ini(), "[Outfits]\nAnyArmor=1\n");
    game::Put32(game::VIEWER + 11 + 19, 0x580);  // found, but another block
    uint8_t code[0x40];
    memcpy(code, game::img + game::VIEWER, sizeof code);
    Start(dll);
    CHECK(Until(8000, [] { return game::rebuilds == 1; }) && Shows(0x100, 0x101, 0x118));
    CHECK(Logged("the character viewer shows the equipped armor: not found on this game version") && !memcmp(code, game::img + game::VIEWER, sizeof code));
}
static void AnyGone(const char* dll) {  // a game version where one place is gone: this switch only, the rest works
    TwoLists();
    Write(Ini(), "[Outfits]\nAnyArmor=1\n");
    memset(game::img + game::SEX, 0xCC, 0x40);
    uint8_t code[game::TEXT_N];
    memcpy(code, game::img + game::TEXT, sizeof code);
    Start(dll);
    CHECK(Until(8000, [] { return Logged("show on any armor is not available: not found on this game version (sites 1 1 1 0"); }));
    Page p = Open(0);
    CHECK(p.Goto("Show on any armor\tnot available") && p.Do(N3PG_ACCEPT) == N3PG_OK && p.Toast().find("not available on this game version") != std::string::npos);
    CHECK(p.Goto("Alice (2 pieces)") && p.Do(N3PG_ACCEPT) == N3PG_OK && Until(8000, [] { return game::rebuilds == 2; }));
    CHECK(game::Word(0, 0) == 0x100 && game::Word(0, 1) == 0x101 && !memcmp(code, game::img + game::TEXT, sizeof code));
}

struct Scenario {
    const char* name;
    void (*run)(const char* dll);
};
static const Scenario kAll[] = {{"wear", Wear}, {"othersave", OtherSave}, {"refuse", Refuse}, {"partners", Partners}, {"oldcore", OldCore}, {"othergame", OtherGame},
                                {"othermenus", OtherMenus}, {"offon", OffOn}, {"body", Body}, {"hidden", Hidden}, {"any", Any}, {"anyboot", AnyBoot}, {"anygone", AnyGone},
                                {"anynoviewer", AnyNoViewer}, {"notebody", NoteBody}, {"noteoutfits", NoteOutfits}, {"notemenuoff", NoteMenuOff},
                                {"noteactive", NoteActive}, {"noteloader", NoteLoader}, {"notesame", NoteSame}, {"notenooutfit", NoteNoOutfit}};

static HANDLE Spawn(const std::string& here, const char* self, const char* dll, const char* name) {
    const std::string dir = here + "\\ofrun_" + name, exe = dir + "\\Nioh3.exe", mod = dir + "\\Nioh3Outfits.dll";
    CreateDirectoryA(dir.c_str(), nullptr);
    for (const char* f : {"\\Nioh3Outfits.state", "\\Nioh3Outfits.ini", "\\shrine-outfits.tsv", "\\shrine-outfit-body.tsv", "\\shrine-skins\\m\\skin.json",
                          "\\Mods\\Outfits\\overlay\\overlay-status.txt"}) DeleteFileA((dir + f).c_str());
    CHECK(CopyFileA(self, exe.c_str(), FALSE) && CopyFileA(dll, mod.c_str(), FALSE));
    std::string cmd = "\"" + exe + "\" \"" + mod + "\" " + name;
    STARTUPINFOA si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    CHECK(CreateProcessA(exe.c_str(), &cmd[0], nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi));
    if (pi.hThread) CloseHandle(pi.hThread);
    return pi.hProcess;
}
int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) return 2;
    if (argc > 2) {
        for (const Scenario& s : kAll) {
            if (strcmp(s.name, argv[2])) continue;
            game::Create();
            s.run(argv[1]);
            printf("  %s: %s\n", s.name, g_fail ? "FAIL" : "ok");
            TerminateProcess(GetCurrentProcess(), g_fail ? 1 : 0);  // the worker never ends
        }
        return 2;
    }
    char self[MAX_PATH], dll[MAX_PATH];
    GetModuleFileNameA(nullptr, self, MAX_PATH);
    GetFullPathNameA(argv[1], MAX_PATH, dll, nullptr);
    for (const Scenario& s : kAll) {
        HANDLE h = Spawn(Dir(), self, dll, s.name);
        DWORD rc = 1;
        CHECK(h && WaitForSingleObject(h, 90000) == WAIT_OBJECT_0);
        if (h) { GetExitCodeProcess(h, &rc); TerminateProcess(h, 1); CloseHandle(h); }
        CHECK(rc == 0);
    }
    printf("of_dll_test: %s\n", g_fail ? "FAIL" : "ok");
    return g_fail ? 1 : 0;
}
