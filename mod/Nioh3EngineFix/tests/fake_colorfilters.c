/* fake_colorfilters.c - stand-in Nioh3ColorFilters.dll for menu_tabbar_test.cpp (built by run_menu_tabbar_test.py). Its
   Nioh3Mod_Init publishes a "page.ColorFilters" Page Provider (shared/page_kit.h) with 2.0.27's six Color Filter rows, so the test
   checks the QoL & Visuals > Color Filter sub-tab and Display Overlays > Color Filter in the same place (audit #7). The real page
   is Color Filters' own (mod/colorfilters/colorfilters.cpp) and is not included here (user rule 12). */
#include <stdio.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/page_kit.h"
#define FK_GRAY 0x0098A3AAu
static N3Pk kit;
static const char* const kLabels[] = {"Color filter", "Filter saturation", "Filter contrast", "Filter brightness", "Filter warmth", "Sharpening"};
static void Rows(N3Pk* k, int page, N3PkSink* s) {
    int i;
    (void)k; (void)page;
    n3pk_title(s, "Color Filter");
    for (i = 0; i < 6; ++i) n3pk_row_vc(s, i, FK_GRAY, kLabels[i], i ? (i == 5 ? "< 0 (off) >" : "< 0 >") : "< Off >", FK_GRAY);
}
static void Act(N3Pk* k, int page, int id, uint32_t a) { (void)k; (void)page; (void)id; (void)a; }
static const char* Help(N3Pk* k, int page, int id) { (void)k; (void)page; (void)id; return "Saved in Nioh3ColorFilters.ini."; }
static const N3PkDef kDef = {Rows, Act, Help, 1};
N3PK_PROVIDER(Fake, kit, "ColorFilters", "Color Filter")
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* core) {
    n3pk_init(&kit, &kDef);
    if (!NIOH3_CORE_HAS_V4(core) || !core->svc_publish) return 0;
    return core->svc_publish("page.ColorFilters", N3PAGES_VERSION, &Fake_provider, (uint32_t)sizeof Fake_provider, "ColorFilters");
}
