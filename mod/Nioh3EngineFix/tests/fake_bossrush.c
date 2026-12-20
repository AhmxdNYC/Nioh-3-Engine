/* fake_bossrush.c - stand-in Nioh3BossRush.dll for menu_tabbar_test.cpp (built by run_menu_tabbar_test.py). Its Nioh3Mod_Init
   publishes a small "page.BossRush" Page Provider (shared/page_kit.h) so the test checks how EngineFix hosts the Boss Rush tab
   (same tab, same place as 2.0.27, now drawn by Nioh3BossRush itself; no Boss Rematch bridge). The real pages are Boss Rush's own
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
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* core) {
    n3pk_init(&kit, &kDef);
    if (!NIOH3_CORE_HAS_V4(core) || !core->svc_publish) return 0;
    return core->svc_publish("page.BossRush", N3PAGES_VERSION, &Fake_provider, (uint32_t)sizeof Fake_provider, "BossRush");
}
