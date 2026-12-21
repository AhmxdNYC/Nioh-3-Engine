/* fake_soulcores.c - stand-in Nioh3SoulCores.dll for menu_tabbar_test.cpp (built by run_menu_tabbar_test.py). Its Nioh3Mod_Init
   publishes a small "page.SoulCores" Page Provider (shared/page_kit.h) so the test checks how EngineFix hosts the Soul Cores tab
   (same sub-tab, same place as 2.0.27, now drawn only by Nioh3SoulCores itself; Boss Rematch's OpenSoulCores route is gone). The real
   pages are Soul Cores' own and are not included here (user rule 12). */
#include <stdio.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/page_kit.h"
static N3Pk kit;
static void Rows(N3Pk* k, int page, N3PkSink* s) {
    (void)k; (void)page;
    n3pk_title(s, "Soul Cores");
    n3pk_row(s, 0, 0xDEE9EF, "Transformations", "ON");
    n3pk_row(s, 1, 0xDEE9EF, "Crouch cancel trainer", "OFF");
}
static void Act(N3Pk* k, int page, int id, uint32_t a) { (void)k; (void)page; (void)id; (void)a; }
static const char* Help(N3Pk* k, int page, int id) { (void)k; (void)page; (void)id; return ""; }
static const N3PkDef kDef = {Rows, Act, Help, 1};
N3PK_PROVIDER(Fake, kit, "SoulCores", "Soul Cores")
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* core) {
    n3pk_init(&kit, &kDef);
    if (!NIOH3_CORE_HAS_V4(core) || !core->svc_publish) return 0;
    return core->svc_publish("page.SoulCores", N3PAGES_VERSION, &Fake_provider, (uint32_t)sizeof Fake_provider, "SoulCores");
}
