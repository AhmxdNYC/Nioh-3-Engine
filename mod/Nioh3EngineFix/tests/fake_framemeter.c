/* fake_framemeter.c - stand-in Nioh3FrameMeter.dll for menu_tabbar_test.cpp (built by run_menu_tabbar_test.py). Its Nioh3Mod_Init
   publishes a "page.FrameMeter" Page Provider (shared/page_kit.h) as long as 2.0.27's Frame Meter page (title + 25 lines, the last
   "Key: I-frames") with value colors (gray labels, ON green, MIXED yellow), so the test checks the HUD & Meters > Frame Meter
   sub-tab, the tall snapshot (pages v3) and the value colors (pages v2). The real page is the Frame Meter's own
   (frame_meter/fm_pages.h) and is not included here (user rule 12). */
#include <stdio.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/page_kit.h"
#define FK_GRAY 0x00B4B4B4u
#define FK_GREEN 0x0050C850u
#define FK_YELLOW 0x0040E6FFu
static N3Pk kit;
static const char* const kKeys[] = {"Key: Startup", "Key: Active", "Key: Recovery", "Key: Ki pulse", "Key: Guard", "Key: Hit stun",
                                    "Key: Block stun", "Key: Counter", "Key: Burst", "Key: Grapple", "Key: Dodge", "Key: Super armor",
                                    "Key: Ki window", "Key: Parry", "Key: Cancel", "Key: Throw", "Key: I-frames"};
static void Rows(N3Pk* k, int page, N3PkSink* s) {
    int i;
    (void)k; (void)page;
    n3pk_title(s, "Frame Meter");
    n3pk_row_vc(s, 0, FK_GRAY, "Frame meter style", "< Row >", FK_GRAY);
    n3pk_row_vc(s, 1, FK_GRAY, "Ring size", "< Small >", FK_GRAY);
    n3pk_row_vc(s, 2, FK_GRAY, "Meter size", "< 100% >", FK_GRAY);
    n3pk_row_vc(s, 3, FK_GRAY, "Position X", "< Auto >", FK_GRAY);
    n3pk_row_vc(s, 4, FK_GRAY, "Position Y", "< Auto >", FK_GRAY);
    n3pk_row_vc(s, 5, FK_GRAY, "All frame rows", "MIXED", FK_YELLOW);
    n3pk_row_vc(s, 6, FK_GRAY, "Ki window", "ON", FK_GREEN);
    n3pk_row_vc(s, 7, FK_GRAY, "All key indicators", "ON", FK_GREEN);
    for (i = 0; i < 17; ++i) n3pk_row_vc(s, 8 + i, FK_GRAY, kKeys[i], "ON", FK_GREEN);
}
static void Act(N3Pk* k, int page, int id, uint32_t a) { (void)k; (void)page; (void)id; (void)a; }
static const char* Help(N3Pk* k, int page, int id) { (void)k; (void)page; (void)id; return "Saved in Nioh3FrameMeter.ini."; }
static const N3PkDef kDef = {Rows, Act, Help, 1};
N3PK_PROVIDER(Fake, kit, "FrameMeter", "Frame Meter")
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* core) {
    n3pk_init(&kit, &kDef);
    if (!NIOH3_CORE_HAS_V4(core) || !core->svc_publish) return 0;
    return core->svc_publish("page.FrameMeter", N3PAGES_VERSION, &Fake_provider, (uint32_t)sizeof Fake_provider, "FrameMeter");
}
