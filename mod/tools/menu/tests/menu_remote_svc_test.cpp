// menu_remote_svc_test.cpp - mod/tools/menu/menu/menu_remote_svc.h (menustate v4): without a holder of N3_MENUSTATE_WRITE the write parts change
// nothing, reading works; with one they work; after it lets go they are inert again. No Core and an old Core count as no holder.
#include <cstdio>
#include <cstring>
#include "../../../n3engine/src/core_api.h"
#include "../../../shared/abi/menustate_abi.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { ++fails; fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static Nioh3CoreApi g_table = {};
static const Nioh3CoreApi* g_core = nullptr;
static int g_refs = 0;
static char g_asked[64];
static const Nioh3CoreApi* CoreApi() { return g_core; }
static int Refs(const char* name) {
    strcpy_s(g_asked, name);
    return g_refs;
}

static int g_published = 0;
static int Publish(const char* name, uint32_t version, const void* table, uint32_t size, const char*) {
    g_published = !strcmp(name, N3_MENUSTATE_WRITE) && version == 1 && static_cast<const N3SvcHeader*>(table)->size == size;
    return g_published;
}

namespace menu {  // stand-ins: count what reaches the menu
static int gets = 0, sets = 0, hudGets = 0, hudSets = 0;
static bool (*filter)(uint8_t*, bool) = nullptr;
static bool (*query)(int, unsigned) = nullptr;
static int Remote(const char* key, int set, int value, char* reply, size_t n, unsigned) {
    ++(set ? sets : gets);
    snprintf(reply, n, "%s = %d", key, value);
    return 0;
}
static int RemoteHudIds(const char* ids, char* reply, size_t n, unsigned) {
    ++(ids ? hudSets : hudGets);
    snprintf(reply, n, "hud %s", ids ? ids : "?");
    return 0;
}
static int GameMenuRepeatGate() { return 5; }
static void SetKeyFilter(bool (*f)(uint8_t*, bool)) { filter = f; }
static void SetInputVirtual(bool (*q)(int, unsigned)) { query = q; }
}  // namespace menu
#include "../menu/menu_remote_svc.h"

static int g_keyCalls = 0;
static int ToolKeys(uint8_t* keys, int) {
    ++g_keyCalls;
    keys[0x1C] = 0x80;
    return 1;
}
static int ToolVirtual(int, uint32_t) { return 1; }

static void Inert(const char* when) {
    char r[128] = "";
    uint8_t keys[256] = {};
    const int s = menu::sets, h = menu::hudSets, k = g_keyCalls;
    CHECK(menuremote::Set("GF", 1, nullptr, r, sizeof r, 10) == N3MS_REFUSED && strstr(r, "refused"));
    CHECK(menuremote::Set("HideHudIds", 0, "1,2", r, sizeof r, 10) == N3MS_REFUSED);
    auto* const f = menu::filter;
    auto* const q = menu::query;
    CHECK(menuremote::VirtualInput(&ToolKeys, &ToolVirtual) == N3MS_REFUSED && menu::filter == f && menu::query == q);
    CHECK(menu::sets == s && menu::hudSets == h);
    // what an earlier holder left installed passes the game's own input through
    CHECK(!menuremote::Keys(keys, false) && menuremote::Keys(keys, true) && !keys[0x1C] && g_keyCalls == k && !menuremote::Virtual(0, 0));
    // reading is allowed
    const int g = menu::gets;
    CHECK(menuremote::Get("GF", r, sizeof r, 10) == 0 && menu::gets == g + 1 && menuremote::RepeatGate() == 5);
    if (fails) fprintf(stderr, "  (%s)\n", when);
}

int main() {
    char r[128];
    uint8_t keys[256] = {};
    Inert("no Core");
    CHECK(!menu::filter && !menu::query);
    g_table.version = 3;
    g_table.size = 64;
    g_table.svc_refs = &Refs;
    g_refs = 1;
    g_core = &g_table;
    Inert("Core without services");
    g_table.version = NIOH3_CORE_API_VERSION;
    g_table.size = sizeof g_table;
    g_table.svc_publish = &Publish;
    CHECK(menuremote::PublishLease(&g_table) && g_published);
    g_refs = 0;
    Inert("no test tool");
    CHECK(!strcmp(g_asked, N3_MENUSTATE_WRITE));

    g_refs = 1;
    CHECK(menuremote::Set("GF", 1, nullptr, r, sizeof r, 10) == 0 && menu::sets == 1 && !strcmp(r, "GF = 1"));
    CHECK(menuremote::Set("HideHudIds", 0, "1,2", r, sizeof r, 10) == 0 && menu::hudSets == 1 && !strcmp(r, "hud 1,2"));
    CHECK(menuremote::Get("hidehudids", r, sizeof r, 10) == 0 && menu::hudGets == 1);
    CHECK(menuremote::Set(nullptr, 1, nullptr, r, sizeof r, 10) == -1 && menuremote::Get("GF", nullptr, 0, 10) == -1);
    CHECK(menuremote::VirtualInput(&ToolKeys, &ToolVirtual) == 1 && menu::filter && menu::query);
    CHECK(menu::filter(keys, false) && keys[0x1C] == 0x80 && g_keyCalls == 1 && menu::query(0, 0));

    g_refs = 0;  // the tool lets go: its callbacks stay installed but are not called
    Inert("test tool gone");
    CHECK(menu::filter && !menu::filter(keys, false) && !menu::query(0, 0) && g_keyCalls == 1);
    g_refs = 1;
    CHECK(menuremote::VirtualInput(nullptr, nullptr) == 1 && !menu::filter && !menu::query);

    if (fails) { fprintf(stderr, "%d FAILED\n", fails); return 1; }
    puts("menu_remote_svc_test: ALL PASSED");
    return 0;
}
