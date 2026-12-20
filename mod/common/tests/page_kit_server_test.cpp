// page_kit.h end to end through the C table the host sees (pages_abi.h): a fake Core v4 records svc_publish, a fake mod has two
// tabs. Checks: both tabs published under page.<Mod> / page.<Mod>.<Tab>; attach / open / move / accept / back / close; the
// stale-generation and other-host rules; a tab that is not open never reads as open; the mod flag at 0 refuses and closes.
// Build: py -m ziglang c++ -target x86_64-windows-gnu -std=c++17 mod/common/tests/page_kit_server_test.cpp -o page_kit_server_test.exe
#include <stdio.h>
#include <string.h>
#include "../page_kit.h"

static int g_fail = 0;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

// ---- fake Core v4 ----
static char g_pubNames[4][64]; static const void* g_pubTables[4]; static int g_pubN = 0;
static volatile long g_flag = 1;
static int FakePublish(const char* name, uint32_t version, const void* table, uint32_t size, const char* owner) {
    (void)owner;
    if (version != N3PAGES_VERSION || size != sizeof(N3PageProvider) || g_pubN >= 4) return 0;
    snprintf(g_pubNames[g_pubN], 64, "%s", name); g_pubTables[g_pubN++] = table;
    return 1;
}
static volatile long* FakeFlag(const char*) { return &g_flag; }

// ---- fake mod: tab 0 root page 1 (rows 10, 11, Back), page 2 (row 20, Back); tab 1 root page 3 (row 30, Back) ----
enum { kBack = -5 };
static int g_changed = 0, g_acted = 0;
static int Items(int* out, int cap) {
    int n = 0;
    auto add = [&](int v) { if (n < cap) out[n++] = v; };
    if (pk::Page() == 1) { add(10); add(11); add(kBack); }
    else if (pk::Page() == 2) { add(20); add(kBack); }
    else if (pk::Page() == 3) { add(30); add(kBack); }
    return n;
}
static void Row(pk::Add& add, const int* it, int i, bool sel, const char* mk) { add(sel ? pk::cWhite : pk::cGray, sel, "%s row %d", mk, it[i]); }
static void Title(char* b, size_t n) { snprintf(b, n, "Fake - page %d", pk::Page()); }
static void Change(int item, int dir) { g_changed = item * 10 + (dir > 0 ? 1 : 2); }
static bool Act(int item) {
    g_acted = item;
    if (item == 11) { pk::Enter(2); return false; }
    if (item == kBack) return !pk::Trail().Back(pk::Sel());
    if (item == 30) { pk::GotoTab("page.Other"); return true; }  // cross-tab jump
    return item == 20;  // closes the menu
}
static const pk::Pages kPages = {
    "Fake", 2, {{nullptr, "Fake", 1}, {"Two", "Two", 3}}, kBack, Items, Row, Title, nullptr, nullptr, Change, Act, nullptr, nullptr, nullptr, nullptr, nullptr};

static N3PageSnapshot Snap(const N3PageProvider* p, uint64_t session) {
    N3PageSnapshot s{}; s.size = sizeof s; s.version = N3PAGES_SNAPSHOT_VERSION;
    EXPECT(p->copy_snapshot(session, &s, sizeof s) == N3PG_OK);
    return s;
}
static void Pump() { pk::detail::WorkerPass(); }

int main() {
    Nioh3CoreApi core{};
    core.version = NIOH3_CORE_API_VERSION; core.size = sizeof core;
    core.mod_flag = FakeFlag; core.svc_publish = FakePublish;
    core.svc_get = [](const char*, uint32_t, uint32_t*) -> const void* { return nullptr; };
    core.ctx_get = [](const char*, int64_t d) { return d; };
    EXPECT(NIOH3_CORE_HAS_V4(&core));
    // no worker thread: the test runs each worker pass itself (Pump)
    EXPECT(pk::Start(&kPages, &core, nullptr, false) == 2);
    EXPECT(g_pubN == 2 && !strcmp(g_pubNames[0], "page.Fake") && !strcmp(g_pubNames[1], "page.Fake.Two"));
    const N3PageProvider* t0 = (const N3PageProvider*)g_pubTables[0];
    const N3PageProvider* t1 = (const N3PageProvider*)g_pubTables[1];
    EXPECT(t0->hdr.size == sizeof(N3PageProvider) && !strcmp(t0->mod, "Fake") && !strcmp(t1->title, "Two"));
    EXPECT((t0->caps & N3PAGES_REQUIRED_CAPS) == N3PAGES_REQUIRED_CAPS && !t0->present_cover);

    uint64_t s0 = 0, s1 = 0, other = 0;
    EXPECT(t0->attach(77, &s0) == N3PG_OK && s0);
    EXPECT(t1->attach(77, &s1) == N3PG_OK && s1 == s0);  // one host, one session for both tabs
    EXPECT(t0->attach(78, &other) == N3PG_BUSY);
    Pump(); Pump();
    N3PageSnapshot s = Snap(t0, s0);
    EXPECT((s.flags & N3PG_F_READY) && !(s.flags & N3PG_F_OPEN));
    EXPECT(t0->post(s0, s.generation + 5, N3PG_OPEN) == N3PG_STALE_GEN);
    EXPECT(t0->post(s0, s.generation, N3PG_OPEN) == N3PG_OK);
    Pump(); Pump();
    s = Snap(t0, s0);
    EXPECT(s.flags & N3PG_F_OPEN);
    EXPECT(s.row_count == 6);  // title, Mod menu, Close, 10, 11, Back
    EXPECT(!strncmp(s.rows[0].text, "Fake - page 1", 13));
    EXPECT(strstr(s.rows[1].text, "Mod menu") && s.rows[3].selected == 1);  // cursor on the first page row
    EXPECT(!(Snap(t1, s1).flags & N3PG_F_OPEN));  // the other tab is not open
    // Down, Right on row 11
    EXPECT(t0->post(s0, s.generation, N3PG_DOWN) == N3PG_OK); Pump(); s = Snap(t0, s0);
    EXPECT(t0->post(s0, s.generation, N3PG_RIGHT) == N3PG_OK); Pump(); s = Snap(t0, s0);
    EXPECT(g_changed == 111);
    // Accept on 11 enters page 2; Back returns to page 1 on row 11
    EXPECT(t0->post(s0, s.generation, N3PG_ACCEPT) == N3PG_OK); Pump(); Pump(); s = Snap(t0, s0);
    EXPECT(pk::Page() == 2 && !strncmp(s.rows[0].text, "Fake - page 2", 13));
    EXPECT(t0->post(s0, s.generation, N3PG_BACK) == N3PG_OK); Pump(); Pump(); s = Snap(t0, s0);
    EXPECT(pk::Page() == 1 && pk::Sel() == 1);
    // Accept on 'Mod menu' closes with HOST_MENU
    EXPECT(t0->post(s0, s.generation, N3PG_UP) == N3PG_OK); Pump(); s = Snap(t0, s0);
    EXPECT(t0->post(s0, s.generation, N3PG_UP) == N3PG_OK); Pump(); s = Snap(t0, s0);
    EXPECT(t0->post(s0, s.generation, N3PG_UP) == N3PG_OK); Pump(); s = Snap(t0, s0);
    EXPECT(pk::Sel() == -2);
    EXPECT(t0->post(s0, s.generation, N3PG_ACCEPT) == N3PG_OK); Pump(); Pump(); s = Snap(t0, s0);
    EXPECT(!(s.flags & N3PG_F_OPEN) && (s.flags & N3PG_F_HOST_MENU));
    // RESUME on tab 1 opens its root; RESUME on tab 0 comes back on page 1, row 'Mod menu' where it was left
    EXPECT(t1->post(s1, s.generation, N3PG_RESUME) == N3PG_OK); Pump(); Pump();
    s = Snap(t1, s1);
    EXPECT((s.flags & N3PG_F_OPEN) && pk::Page() == 3 && pk::CurrentTab() == 1);
    EXPECT(!(Snap(t0, s0).flags & N3PG_F_OPEN));
    EXPECT(t0->post(s0, s.generation, N3PG_RESUME) == N3PG_OK); Pump(); Pump();
    EXPECT(pk::Page() == 1 && pk::Sel() == -2 && pk::CurrentTab() == 0);
    // tab 1's row 30 jumps to page.Other: CLOSE_REQ + GOTO, goto_tab names it; a later open clears it
    s = Snap(t1, s1);
    EXPECT(t1->post(s1, s.generation, N3PG_OPEN) == N3PG_OK); Pump(); Pump();
    s = Snap(t1, s1);
    EXPECT(pk::Page() == 3);
    EXPECT(t1->post(s1, s.generation, N3PG_ACCEPT) == N3PG_OK); Pump();
    s = Snap(t1, s1);
    EXPECT((s.flags & N3PG_F_GOTO) && (s.flags & N3PG_F_CLOSE_REQ));
    EXPECT(t1->goto_tab && t1->goto_tab(s1) && !strcmp(t1->goto_tab(s1), "page.Other"));
    EXPECT(t1->goto_tab(s1 + 1) == nullptr);
    Pump(); s = Snap(t1, s1);
    EXPECT(!(s.flags & N3PG_F_GOTO));  // one snapshot only
    EXPECT(!pk::ServicePresent("page.Other"));  // fake svc_get: absent
    EXPECT(t0->post(s0, s.generation, N3PG_OPEN) == N3PG_OK); Pump(); Pump();
    // CLOSE ignores generation
    EXPECT(t0->post(s0, 0, N3PG_CLOSE) == N3PG_OK); Pump();
    EXPECT(!pk::MenuOpen());
    // mod off on the Mods page: refused, and an open tab closes
    s = Snap(t0, s0);
    EXPECT(t0->post(s0, s.generation, N3PG_OPEN) == N3PG_OK); Pump(); Pump();
    EXPECT(pk::MenuOpen());
    g_flag = 0; Pump();
    EXPECT(!pk::MenuOpen());
    s = Snap(t0, s0);
    EXPECT(t0->post(s0, s.generation, N3PG_OPEN) == N3PG_UNAVAILABLE);
    uint64_t again = 0;
    EXPECT(t0->detach(s0) == N3PG_OK);
    EXPECT(t0->attach(77, &again) == N3PG_UNAVAILABLE);
    g_flag = 1;
    EXPECT(t0->attach(79, &again) == N3PG_OK && again != s0);  // after detach a new host may attach
    if (g_fail) { printf("page_kit_server_test: %d failure(s)\n", g_fail); return 1; }
    printf("page_kit_server_test: ok\n");
    return 0;
}
