/* fake_carnage.c - stand-in Nioh3Carnage.dll for menu_tabbar_test.cpp (built by run_menu_tabbar_test.py). Its Nioh3Mod_Init
   publishes a small "page.Carnage" Page Provider (shared/page_kit.h), so the test checks where EngineFix shows the Carnage Select
   sub-tab. The real page is the mod's own (mod/carnage) and is not included here (user rule 12). */
#include <stdio.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/page_kit.h"
static N3Pk kit;
static void Rows(N3Pk* k, int page, N3PkSink* s) {
    (void)k; (void)page;
    n3pk_title(s, "Carnage Select");
    n3pk_row(s, 0, 0xDEE9EF, "Carnage floor", "1");
    n3pk_row(s, 1, 0xDEE9EF, "Carnage start", "A: go");
}
static void Act(N3Pk* k, int page, int id, uint32_t a) { (void)k; (void)page; (void)id; (void)a; }
static const char* Help(N3Pk* k, int page, int id) { (void)k; (void)page; (void)id; return ""; }
static const N3PkDef kDef = {Rows, Act, Help, 1};
N3PK_PROVIDER(Fake, kit, "Carnage", "Carnage Select")
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* core) {
    n3pk_init(&kit, &kDef);
    if (!NIOH3_CORE_HAS_V4(core) || !core->svc_publish) return 0;
    return core->svc_publish("page.Carnage", N3PAGES_VERSION, &Fake_provider, (uint32_t)sizeof Fake_provider, "Carnage");
}
