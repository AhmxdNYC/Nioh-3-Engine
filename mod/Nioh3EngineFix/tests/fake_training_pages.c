/* fake_training_pages.c - stand-in for Training's own tabs in menu_tabbar_test.cpp (built by run_menu_tabbar_test.py): Nioh3Mod_Init
   publishes "page.Training" and "page.Training.Player" (shared/page_kit.h), one small page each, so the test checks how EngineFix
   hosts Training's tabs in Combat & Gameplay (same tabs, same places as 2.0.27; Boss Rematch's bridge no longer draws them). */
#include <stdio.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/page_kit.h"
static N3Pk trKit, plKit;
static void TrRows(N3Pk* k, int page, N3PkSink* s) { (void)k; (void)page; n3pk_title(s, "Training"); n3pk_row(s, 0, 0xDEE9EF, "Location", "Shrine"); }
static void PlRows(N3Pk* k, int page, N3PkSink* s) { (void)k; (void)page; n3pk_title(s, "Player"); n3pk_row(s, 0, 0xDEE9EF, "Health", "Normal"); }
static void Act(N3Pk* k, int page, int id, uint32_t a) { (void)k; (void)page; (void)id; (void)a; }
static const char* Help(N3Pk* k, int page, int id) { (void)k; (void)page; (void)id; return ""; }
static const N3PkDef kTr = {TrRows, Act, Help, 1}, kPl = {PlRows, Act, Help, 1};
N3PK_PROVIDER(Tr, trKit, "Training", "Training")
N3PK_PROVIDER(Pl, plKit, "Training", "Player")
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* core) {
    n3pk_init(&trKit, &kTr); n3pk_init(&plKit, &kPl);
    if (!NIOH3_CORE_HAS_V4(core) || !core->svc_publish) return 0;
    return core->svc_publish("page.Training", N3PAGES_VERSION, &Tr_provider, (uint32_t)sizeof Tr_provider, "Training") &&
           core->svc_publish("page.Training.Player", N3PAGES_VERSION, &Pl_provider, (uint32_t)sizeof Pl_provider, "Training");
}
