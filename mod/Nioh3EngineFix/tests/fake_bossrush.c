/* fake_bossrush.c - stand-in Nioh3BossRush.dll for menu_tabbar_test.cpp (built by run_menu_tabbar_test.py). Its Nioh3Mod_Init
   publishes two small Page Providers (shared/page_kit.h): the tab's first page "page.BossRush.Home", whose rows jump to One boss or A run, and
   A run, "page.BossRush". One boss is host_fixture's (menu_harness.cpp). The real pages are Boss Rush's own
   (mod/bossrush) and are not included here (user rule 12). */
#include <stdio.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/page_kit.h"
__declspec(dllexport) int g_fakeRushStarted = 0;
static N3Pk kit;
static void Rows(N3Pk* k, int page, N3PkSink* s) {
    (void)k; (void)page;
    n3pk_title(s, "Boss Rush");
    n3pk_row(s, 0, 0xDEE9EF, "Main story", "A: start");
    n3pk_row(s, 1, 0xDEE9EF, "Gauntlet", "A: start");
}
static void Act(N3Pk* k, int page, int id, uint32_t a) {
    (void)page;
    if (a == N3PG_ACCEPT) { g_fakeRushStarted = id + 1; n3pk_close_menu(k); }
}
static const char* Help(N3Pk* k, int page, int id) { (void)k; (void)page; (void)id; return ""; }
static const N3PkDef kDef = {Rows, Act, Help, 1};
N3PK_PROVIDER(Fake, kit, "BossRush", "Boss Rush")
/* The first page: a row closes it and asks for the page to open (N3PG_F_GOTO), as the real one does (mod/bossrush/home_page.h) */
static N3Pk home;
static const char* homeGoto;
static void HomeRows(N3Pk* k, int page, N3PkSink* s) {
    (void)k; (void)page;
    n3pk_title(s, "Boss Rush");
    n3pk_row(s, 0, 0xDEE9EF, "One boss", "A: open");
    n3pk_row(s, 1, 0xDEE9EF, "A run", "A: open");
}
static void HomeAct(N3Pk* k, int page, int id, uint32_t a) {
    (void)page;
    if (a == N3PG_ACCEPT) { homeGoto = id ? "page.BossRush" : "page.BossRush.Match"; n3pk_close_menu(k); }
}
static const N3PkDef kHomeDef = {HomeRows, HomeAct, Help, 1};
N3PK_PROVIDER(Home, home, "BossRush", "Boss Rush")
static int HomeCopy(uint64_t s, N3PageSnapshot* o, uint32_t b) {
    const int rc = Home_copy(s, o, b);
    if (rc == N3PG_OK && homeGoto && (o->flags & N3PG_F_CLOSE_REQ)) o->flags |= N3PG_F_GOTO;
    return rc;
}
static const char* HomeGoto(uint64_t s) { const char* g = homeGoto; (void)s; homeGoto = NULL; return g; }
static const N3PageProvider HomeTab = {N3_SVC_HDR(N3PageProvider, N3PAGES_VERSION), "BossRush", "Boss Rush", N3PAGES_REQUIRED_CAPS, 0, Home_attach, Home_detach, Home_post, HomeCopy, NULL, HomeGoto, NULL};
/* N3_LOOK_RUSH = a page the real mod wrote (mod/bossrush/tests/rush_page_test.cpp, one N3PageSnapshot): the tab shows it as it is, for the
   pictures of run_menu_look_test.py. With the real provider's caps: a window of the page, no list. */
static N3PageSnapshot real;
static int RealCopy(uint64_t s, N3PageSnapshot* o, uint32_t b) {
    const int rc = Fake_copy(s, o, b);
    if (rc != N3PG_OK) return rc;
    o->row_count = real.row_count;
    memcpy(o->rows, real.rows, sizeof o->rows);
    memcpy(o->footer, real.footer, sizeof o->footer);
    return rc;
}
static const N3PageProvider Real_provider = {N3_SVC_HDR(N3PageProvider, N3PAGES_VERSION), "BossRush", "Boss Rush", N3PAGES_REQUIRED_CAPS, 0, Fake_attach, Fake_detach, Fake_post, RealCopy, NULL, NULL, NULL};
static int RealPage(void) {
    char path[MAX_PATH];
    const DWORD n = GetEnvironmentVariableA("N3_LOOK_RUSH", path, sizeof path);
    HANDLE h; DWORD got = 0;
    if (!n || n >= sizeof path) return 0;
    h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    if (!ReadFile(h, &real, sizeof real, &got, NULL)) got = 0;
    CloseHandle(h);
    return got == sizeof real;
}
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* core) {
    n3pk_init(&kit, &kDef);
    n3pk_init(&home, &kHomeDef);
    if (!NIOH3_CORE_HAS_V4(core) || !core->svc_publish) return 0;
    if (!core->svc_publish("page.BossRush.Home", N3PAGES_VERSION, &HomeTab, (uint32_t)sizeof HomeTab, "BossRush")) return 0;
    if (RealPage()) return core->svc_publish("page.BossRush", N3PAGES_VERSION, &Real_provider, (uint32_t)sizeof Real_provider, "BossRush");
    return core->svc_publish("page.BossRush", N3PAGES_VERSION, &Fake_provider, (uint32_t)sizeof Fake_provider, "BossRush");
}
