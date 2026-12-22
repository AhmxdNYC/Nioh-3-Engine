// menu_dll_test.cpp - the built Nioh3Menu.dll under a made-up Core and with no other module, one process per case; no game.
//   menu_dll_test <Nioh3Menu.dll> alone|refused|oldcore
// The made-up loader never gets done, so the DLL starts no hook, no window and no update check here: this is its state while mods load.
#include <windows.h>
#include <share.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include "../../../n3engine/src/core_api.h"
#include "../../../shared/abi/menustate_abi.h"
#include "../../../shared/abi/n3svc.h"
#include "../../../shared/abi/overlay_abi.h"
#include "../../../shared/ef_ctx_keys.h"

static int g_bad;
#define CHECK(c) do { if (!(c)) { ++g_bad; std::printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static std::string g_refuse;
static const N3MenuStateApi* g_ms;
static const N3OverlayApi* g_ov;
static std::map<std::string, int64_t> g_ctx;

static void FLog(const char*, int, const char*, ...) {}
static int FPublish(const char* name, uint32_t v, const void* t, uint32_t size, const char* owner) {
    const auto* h = static_cast<const N3SvcHeader*>(t);
    if (strcmp(owner, "Menu") || h->size != size || g_refuse == name) return 0;
    if (!strcmp(name, N3_MENUSTATE_SVC) && v == N3_MENUSTATE_VERSION && size == sizeof(N3MenuStateApi)) g_ms = static_cast<const N3MenuStateApi*>(t);
    if (!strcmp(name, N3_OVERLAY_SVC) && v == N3_OVERLAY_VERSION && size == sizeof(N3OverlayApi)) g_ov = static_cast<const N3OverlayApi*>(t);
    return 1;
}
static const void* FGet(const char*, uint32_t, uint32_t* size) { if (size) *size = 0; return nullptr; }
static int FAcquire(const char*, const char*) { return 0; }
static void FSet(const char* k, int64_t v) { g_ctx[k] = v; }
static int64_t FCtx(const char* k, int64_t def) { const auto i = g_ctx.find(k); return i == g_ctx.end() ? def : i->second; }
static uintptr_t FScan(const char*) { return 0; }
static int FTick(int, void (*)(void*), void*, volatile long*, const char*) { return 1; }

// nothing draws yet: every call answers, with the "no" the ABI headers define
static void NothingDrawn() {
    char p[4] = "xy", r[4] = "xy";
    const uint32_t px = 0;
    CHECK(g_ms->menu_open() == 0 && g_ms->game_menu_gate() == 0 && g_ms->overlay_hide() == 0);
    CHECK(g_ms->take_action(p, sizeof p, r, sizeof r) == 0);
    int x = 7, y = 7;
    uint64_t at = 7;
    g_ms->last_right_stick(&x, &y, &at);
    CHECK(x == 0 && y == 0 && at == 0);
    const char* const lines[] = {"a"};
    CHECK(g_ov->notice_show(lines, 1, 5.0f) == 0 || g_ov->notice_done() == 0);
    CHECK(g_ov->layer_set(0, 0, 0, 1, 1, 1, 1, &px, 4, 1.0f) == 0 || g_ov->layer_live() == 0);
    g_ov->layer_hide(0);
    CHECK(g_ov->layer_live() == 0 && g_ov->fade_alpha() == -1);
}

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    const std::string how = argv[2];
    static Nioh3CoreApi core{};
    core.version = NIOH3_CORE_API_VERSION;
    core.size = sizeof core;
    core.log = FLog;
    core.svc_publish = FPublish;
    core.svc_get = FGet;
    core.svc_acquire = FAcquire;
    core.ctx_set = FSet;
    core.ctx_get = FCtx;
    core.sig_scan = FScan;
    core.tick_add = FTick;
    if (how == "oldcore") { core.version = 3; core.size = NIOH3_CORE_API_V3_SIZE; }
    if (how == "refused") g_refuse = N3_OVERLAY_SVC;
    std::string log = argv[1];
    log.replace(log.size() - 4, 4, ".log");
    DeleteFileA(log.c_str());
    const HMODULE dll = LoadLibraryA(argv[1]);
    const auto init = dll ? reinterpret_cast<Nioh3Mod_Init_t>(GetProcAddress(dll, "Nioh3Mod_Init")) : nullptr;
    if (!init) { std::printf("%s did not load (%lu)\n", argv[1], GetLastError()); return 1; }
    CHECK(init(nullptr) == 0);
    const int r = init(&core);
    if (how == "oldcore") CHECK(r == 0 && !g_ms && !g_ov && g_ctx.empty());
    else if (how == "refused") CHECK(r == 0);
    else {
        CHECK(r == 1 && g_ms && g_ov && FCtx(N3CTX_EF_CTLFEAT, -1) == 1);  // the mods read it in their Init
        if (g_ms && g_ov) NothingDrawn();
        char text[2000] = "";
        if (FILE* f = _fsopen(log.c_str(), "rb", _SH_DENYNO)) { text[fread(text, 1, sizeof text - 1, f)] = 0; fclose(f); }
        CHECK(strstr(text, "started, on"));
    }
    std::printf("menu_dll_test %s: %s\n", argv[2], g_bad ? "FAILED" : "ok");
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), g_bad != 0);  // the DLL's threads are still waiting for the loader
    return 1;
}
