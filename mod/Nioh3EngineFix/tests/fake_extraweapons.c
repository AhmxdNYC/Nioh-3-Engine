/* fake_extraweapons.c - stand-in Nioh3ExtraWeapons.dll for menu_tabbar_test.cpp (built by run_menu_tabbar_test.py). Its
   Nioh3Mod_Init publishes a small "page.ExtraWeapons" Page Provider (shared/page_kit.h) shaped like Weapon slots: Left / Right picks
   weapon 3, A sets it. The Extra Weapons' own pages (extraweapons/ew_pages.h) are tested in extraweapons/tests/ew_pages_test.c and
   are not included here, so an edit there never rebuilds EngineFix (user rule 12, tools/fastrel/tests/test_isolation.py). */
#include <stdio.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/page_kit.h"
__declspec(dllexport) int g_fakeSetStyle = -1, g_fakeSetPos = -1, g_fakeSetBag = -9;
static N3Pk kit;
static int pick = -1;  /* weapon 3: -1 = (empty), 0 = Odachi (bag 9) */
static void Rows(N3Pk* k, int page, N3PkSink* s) {
    (void)k; (void)page;
    n3pk_title(s, "Weapon slots");
    n3pk_row(s, 0, 0xDEE9EF, "Weapon list for", "Samurai");
    n3pk_row(s, 1, 0x67B5E5, "Weapon 1", "Katana 101 (in your hands)");
    n3pk_row(s, 2, 0xDEE9EF, "Weapon 2", "Katana 202");
    n3pk_row(s, 3, 0xDEE9EF, "Weapon 3 (extra)", pick < 0 ? "(empty)" : "Odachi");
}
static void Act(N3Pk* k, int page, int id, uint32_t a) {
    (void)page;
    if (id != 3) return;
    if (a == N3PG_LEFT || a == N3PG_RIGHT) { pick = pick < 0 ? 0 : -1; return; }
    if (a != N3PG_ACCEPT) return;
    if (pick < 0) { n3pk_toast(k, 0x67B5E5, "Pick a weapon with Left / Right first, then A."); return; }
    g_fakeSetStyle = 0; g_fakeSetPos = 2; g_fakeSetBag = 9;
    n3pk_toast(k, 0xB8C4CE, "Samurai extra weapon: Odachi. Saved.");
}
static const char* Help(N3Pk* k, int page, int id) { (void)k; (void)page; (void)id; return ""; }
static const N3PkDef kDef = {Rows, Act, Help, 1};
N3PK_PROVIDER(Fake, kit, "ExtraWeapons", "Weapon slots")
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* core) {
    n3pk_init(&kit, &kDef);
    if (!NIOH3_CORE_HAS_V4(core) || !core->svc_publish) return 0;
    return core->svc_publish("page.ExtraWeapons", N3PAGES_VERSION, &Fake_provider, (uint32_t)sizeof Fake_provider, "ExtraWeapons");
}
