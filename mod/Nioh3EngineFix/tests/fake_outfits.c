/* fake_outfits.c - stand-in Nioh3Outfits.dll for menu_tabbar_test.cpp (built by run_menu_tabbar_test.py). Its Nioh3Mod_Init
   publishes the two Page Providers "page.Outfits" and "page.Outfits.Body", so the test checks the Outfits top tab and its two
   sub-tabs in the same place. The real pages are the mod's own (mod/outfits) and are not included here (user rule 12). */
#include <stdio.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/page_kit.h"
static N3Pk g_wear, g_body;
static void WearRows(N3Pk* k, int page, N3PkSink* s) {
    (void)k; (void)page;
    n3pk_title(s, "Outfits");
    n3pk_row(s, 0, 0x00FFFFFFu, "Alice (2 pieces)", NULL);
    n3pk_row(s, 1, 0x00FFFFFFu, "Original look (every piece)", NULL);
    n3pk_row(s, 2, 0x00FFFFFFu, "+ Head (1)", "A: open");
    n3pk_row(s, 3, 0x00FFFFFFu, "- Body (1): Alice", "A: fold");
    n3pk_row(s, 4, 0x00FFFFFFu, "Alice - Body", "Wearing  A: wear");
}
static void BodyRows(N3Pk* k, int page, N3PkSink* s) {
    (void)k; (void)page;
    n3pk_title(s, "Outfit Body");
    n3pk_row(s, 0, 0x00FFFFFFu, "Outfit", "< Alice >");
}
static void Act(N3Pk* k, int page, int id, uint32_t a) { (void)k; (void)page; (void)id; (void)a; }
static const char* Help(N3Pk* k, int page, int id) { (void)k; (void)page; (void)id; return ""; }
static const N3PkDef kWear = {WearRows, Act, Help, 1}, kBody = {BodyRows, Act, Help, 1};
N3PK_PROVIDER(Wear, g_wear, "Outfits", "Outfits")
N3PK_PROVIDER(Body, g_body, "Outfits", "Outfit Body")
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* core) {
    n3pk_init(&g_wear, &kWear);
    n3pk_init(&g_body, &kBody);
    if (!NIOH3_CORE_HAS_V4(core) || !core->svc_publish) return 0;
    return core->svc_publish("page.Outfits", N3PAGES_VERSION, &Wear_provider, (uint32_t)sizeof Wear_provider, "Outfits") &&
           core->svc_publish("page.Outfits.Body", N3PAGES_VERSION, &Body_provider, (uint32_t)sizeof Body_provider, "Outfits");
}
