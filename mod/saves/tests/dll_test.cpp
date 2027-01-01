// dll_test.cpp - the built Nioh3Saves.dll under a made-up Core: alone, with an old Core, and beside the Present tool.
//   dll_test.exe <Nioh3Saves.dll> <alone|partners|oldcore>
// LOCALAPPDATA points at a made-up temp folder, and this exe is not the game, so the title gate stays shut: no save is touched.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/pages_abi.h"
#include "../../shared/abi/present_abi.h"
#include "../../shared/abi/reports_abi.h"
#include "../../shared/abi/saves_abi.h"
static int checks = 0, bad = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++bad; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static bool g_partners = false;
static volatile long g_on = 1;
static std::string g_name, g_flagName;
static const N3PageProvider* g_page = nullptr;
static void (*g_tick)(void*) = nullptr;
static volatile long* g_tickGate = nullptr;
static N3PrFilterFn g_filter = nullptr;
static volatile long* g_filterGate = nullptr;
static std::map<std::string, int64_t> g_ctx;
static std::set<std::string> g_asked;  // every service the mod looked up
static int32_t FilterAdd(int32_t, N3PrFilterFn fn, N3PrRefusedFn, void*, volatile long* gate, const char*) { g_filter = fn; g_filterGate = gate; return 1; }
static volatile long* Flag(const char* n) { g_flagName = n; return &g_on; }
static uintptr_t Scan(const char*) { return 1; }
static int Publish(const char* n, uint32_t v, const void* t, uint32_t size, const char*) {
    const auto* h = static_cast<const N3SvcHeader*>(t);
    if (h->version != v || h->size != size) return 0;
    g_name = n; g_page = static_cast<const N3PageProvider*>(t);
    return 1;
}
static const void* Get(const char* n, uint32_t, uint32_t* size) {
    static N3PresentApi pr{};
    g_asked.insert(n);
    pr.hdr = N3_SVC_HDR(N3PresentApi, N3_PRESENT_VERSION); pr.filter_add = &FilterAdd;
    const void* r = !g_partners ? nullptr : !strcmp(n, N3_PRESENT_SVC) ? (const void*)&pr : nullptr;
    if (size) *size = r ? static_cast<const N3SvcHeader*>(r)->size : 0;
    return r;
}
static int TickAdd(int, void (*fn)(void*), void*, volatile long* gate, const char*) { g_tick = fn; g_tickGate = gate; return 1; }
static void CtxSet(const char* k, int64_t v) { g_ctx[k] = v; }
static int64_t CtxGet(const char* k, int64_t d) { const auto i = g_ctx.find(k); return i == g_ctx.end() ? d : i->second; }

static int Look(uint64_t session, N3PageSnapshot& s) {
    memset(&s, 0, sizeof s);
    s.size = sizeof s; s.version = N3PAGES_SNAPSHOT_VERSION;
    return g_page->copy_snapshot(session, &s, sizeof s);
}
static void Frames(int n) {
    for (; n > 0; --n, Sleep(5)) {
        uint32_t sync = 1, flags = 0;
        if (g_filter && (!g_filterGate || *g_filterGate)) CHECK(g_filter(nullptr, nullptr, &sync, &flags, nullptr, 0) == 0 && sync == 1 && flags == 0);
        if (g_tick && (!g_tickGate || *g_tickGate)) g_tick(nullptr);
    }
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) return 2;
    const std::wstring how = argv[2];
    g_partners = how == L"partners";
    wchar_t temp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, temp);
    const std::wstring local = std::wstring(temp) + L"n3saves-dll-none";
    if (!SetEnvironmentVariableW(L"LOCALAPPDATA", local.c_str())) return 2;
    HMODULE dll = LoadLibraryW(argv[1]);
    CHECK(dll != nullptr);
    if (!dll) return 1;
    const auto init = reinterpret_cast<Nioh3Mod_Init_t>(GetProcAddress(dll, "Nioh3Mod_Init"));
    const auto enable = reinterpret_cast<Nioh3Mod_SetEnabled_t>(GetProcAddress(dll, "Nioh3Mod_SetEnabled"));
    CHECK(init && enable);
    if (!init || !enable) return 1;
    Nioh3CoreApi core{};
    core.version = how == L"oldcore" ? 3 : 4;
    core.size = how == L"oldcore" ? (uint32_t)NIOH3_CORE_API_V3_SIZE : (uint32_t)sizeof core;
    core.mod_flag = &Flag; core.sig_scan = &Scan;
    if (core.version == 4) { core.svc_publish = &Publish; core.svc_get = &Get; core.tick_add = &TickAdd; core.ctx_set = &CtxSet; core.ctx_get = &CtxGet; }
    init(&core);
    CHECK(g_flagName == "Saves");
    if (how == L"oldcore") {  // no services: loads, does nothing, survives the switch
        CHECK(!g_page && !g_tick);
        enable(0); enable(1);
    } else {
        CHECK(g_name == "page.Saves" && g_page);
        if (!g_page) return 1;
        CHECK(!strcmp(g_page->mod, "Saves") && (g_page->caps & N3PAGES_REQUIRED_CAPS) == N3PAGES_REQUIRED_CAPS);
        CHECK(g_tick != nullptr && (g_filter != nullptr) == g_partners);
        CHECK(g_tickGate == &g_on);
        Frames(200);
        CHECK(CtxGet(N3CTX_SAVES_PAGE, 0) == 1);  // the tab is there without an idle title too
        uint64_t ses = 0;
        N3PageSnapshot s{};
        CHECK(g_page->attach(5, &ses) == N3PG_OK && Look(ses, s) == N3PG_OK);
        CHECK(g_page->post(ses, s.generation, N3PG_OPEN) == N3PG_OK && Look(ses, s) == N3PG_OK);
        CHECK((s.flags & N3PG_F_OPEN) && !strcmp(s.rows[0].text, "Save files") && !strncmp(s.rows[1].text, "Not possible on this game version", 33) && !s.rows[1].selected);  // this exe is not the game
        for (int i = 0; i < 3; ++i) {  // off and on again: gone, then back
            g_on = 0; enable(0); Frames(5);
            CHECK(Look(ses, s) == N3PG_UNAVAILABLE && CtxGet(N3CTX_SAVES_PAGE, 0) == 0);
            g_on = 1; enable(1); Frames(5);
            CHECK(Look(ses, s) == N3PG_OK && !(s.flags & N3PG_F_OPEN) && CtxGet(N3CTX_SAVES_PAGE, 0) == 1);
            CHECK(g_page->post(ses, s.generation, N3PG_OPEN) == N3PG_OK);
        }
        CHECK(g_page->detach(ses) == N3PG_OK);
        CHECK((g_asked == std::set<std::string>{N3_PRESENT_SVC, N3_REPORTS_SVC}));  // nothing from Engine Fix
    }
    CHECK(GetFileAttributesW(local.c_str()) == INVALID_FILE_ATTRIBUTES);  // nothing was made there
    std::wstring log = argv[1];
    log.replace(log.size() - 4, 4, L".log");
    CHECK(GetFileAttributesW(log.c_str()) != INVALID_FILE_ATTRIBUTES);
    printf("%s: Nioh3Saves.dll, %ls: %d checks, %d failed\n", bad ? "FAILED" : "ALL PASSED", how.c_str(), checks, bad);
    return bad ? 1 : 0;
}
