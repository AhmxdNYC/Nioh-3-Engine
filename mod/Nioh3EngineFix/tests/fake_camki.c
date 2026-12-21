/* fake_camki.c - stand-in Nioh3CamKiProbe.dll for menu_tabbar_test.cpp (built by run_menu_tabbar_test.py). Its Nioh3Mod_Init
   publishes a "page.CamKi" Page Provider (shared/page_kit.h) with 2.0.27's ten Camera Customization rows, so the test checks the
   QoL & Visuals > Camera sub-tab and the root list in the same place (audit #6). The real page is CamKi's own
   (mod/camki/cam_pages.cpp, tested by Nioh3CamKiProbe/tests/cam_pages_calc_test.cpp) and is not included here (user rule 12). */
#include <stdio.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/page_kit.h"
#define FK_GRAY 0x0098A3AAu
static N3Pk kit;
static const char* const kLabels[] = {"Camera left / right", "Camera down / up", "Distance (closer / farther)", "Lens (narrower / wider)",
                                      "Lock-on camera", "Rotate camera", "Tilt camera", "Camera floor gap", "Return to default camera",
                                      "Camera effects off"};
static void Rows(N3Pk* k, int page, N3PkSink* s) {
    int i;
    (void)k; (void)page;
    n3pk_title(s, "Camera Customization");
    for (i = 0; i < 10; ++i) n3pk_row_vc(s, i, FK_GRAY, kLabels[i], i == 8 ? "default" : i == 9 ? "game" : "< 0 (default) >", FK_GRAY);
}
static void Act(N3Pk* k, int page, int id, uint32_t a) { (void)k; (void)page; (void)id; (void)a; }
static const char* Help(N3Pk* k, int page, int id) { (void)k; (void)page; (void)id; return "Saved in Nioh3CamKiProbe.ini."; }
static const N3PkDef kDef = {Rows, Act, Help, 1};
N3PK_PROVIDER(Fake, kit, "CamKi", "Camera Customization")
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* core) {
    n3pk_init(&kit, &kDef);
    if (!NIOH3_CORE_HAS_V4(core) || !core->svc_publish) return 0;
    return core->svc_publish("page.CamKi", N3PAGES_VERSION, &Fake_provider, (uint32_t)sizeof Fake_provider, "CamKi");
}
