/* fake_stylemeter.c - stand-in Nioh3StyleMeter.dll for menu_tabbar_test.cpp (built by run_menu_tabbar_test.py). Its Nioh3Mod_Init
   publishes a small "page.StyleMeter" Page Provider (shared/page_kit.h) shaped like Best scores: a boss list, a boss page, a card
   that closes the menu and a two-press delete, so the test checks how EngineFix HOSTS a provider. It does not include the Style
   Meter's own pages (style_meter/sm_pages.h): those are tested in stylemeter/tests/sm_pages_test.c, and an edit there must not
   rebuild EngineFix (user rule 12, tools/fastrel/tests/test_isolation.py). */
#define N3_SM_ABI_NO_PAD
#include <stdio.h>
#include "../../shared/sm_abi.h"
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/page_kit.h"
static int n[2] = {2, 1};
static const char* const names[2] = {"Yamagata Masakage", "Ippon-Datara"};
__declspec(dllexport) int g_fakeShown = -1, g_fakeDeleted = -9;
static int Bosses(void) { return (n[0] > 0) + (n[1] > 0); }
static int Boss(int i, char* name, int cap) { if (i < 0 || i > 1) return 0; snprintf(name, (size_t)cap, "%s", names[i]); return n[i]; }
static int Text(int i, int j, char* out, int cap) { if (i < 0 || i > 1 || j >= n[i]) return 0; return snprintf(out, (size_t)cap, "SS      %d.0/7  1:2%d  hits %d", 6 - j, j, j); }
static int Show(int i, int j) { g_fakeShown = i * 10 + j; return 1; }
static int Del(int i, int j) { if (i < 0 || i > 1) return 0; g_fakeDeleted = i * 10 + j; n[i] = j < 0 ? 0 : n[i] - 1; return 1; }
static StyleMeterApi api;
__declspec(dllexport) StyleMeterApi* Nioh3StyleMeter_GetApi(void) {
    api.version = N3_STYLEMETER_VERSION; api.ScoreBosses = Bosses; api.ScoreBoss = Boss; api.ScoreText = Text;
    api.ScoreShowCard = Show; api.ScoreDelete = Del;
    return &api;
}
static N3Pk kit;
static int boss = 0, confirm = -1;
static void Rows(N3Pk* k, int page, N3PkSink* s) {
    char nm[96], t[128], lab[160];
    int i;
    (void)k;
    if (page == 1) {
        n3pk_title(s, "Best scores (style meter result cards)");
        for (i = 0; i < 2; ++i) if (Boss(i, nm, sizeof nm) > 0) { snprintf(lab, sizeof lab, "%s   %d scores", nm, n[i]); n3pk_row(s, i, 0xDEE9EF, lab, "A: open"); }
        return;
    }
    Boss(boss, nm, sizeof nm);
    n3pk_title(s, "Best scores - %s", nm);
    for (i = 0; i < n[boss]; ++i) { Text(boss, i, t, sizeof t); snprintf(lab, sizeof lab, "%d. %s", i + 1, t); n3pk_row(s, 100 + i, 0x67B5E5, lab, "A: card"); }
    n3pk_row(s, 200, 0x98A3AA, "Delete all scores of this boss", "A (twice)");
}
static void Act(N3Pk* k, int page, int id, uint32_t a) {
    if (page == 1) { if (a == N3PG_ACCEPT) { boss = id; confirm = -1; n3pk_push(k, 2); } return; }
    if (id >= 100 && id < 200 && a == N3PG_ACCEPT) { if (Show(boss, id - 100) == 1) n3pk_close_menu(k); return; }
    if (id >= 100 && id < 200 && a == N3PG_LEFT) {
        if (confirm != id) { confirm = id; n3pk_toast(k, 0x9491F2, "Press Left again to delete score %d.", id - 99); return; }
        confirm = -1; Del(boss, id - 100); n3pk_toast(k, 0xB8C4CE, "Score deleted.");
    }
}
static const char* Help(N3Pk* k, int page, int id) { (void)k; (void)page; (void)id; return ""; }
static const N3PkDef kDef = {Rows, Act, Help, 1};
N3PK_PROVIDER(Fake, kit, "StyleMeter", "Best scores")
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* core) {
    n3pk_init(&kit, &kDef);
    if (!NIOH3_CORE_HAS_V4(core) || !core->svc_publish) return 0;
    return core->svc_publish("page.StyleMeter", N3PAGES_VERSION, &Fake_provider, (uint32_t)sizeof Fake_provider, "StyleMeter");
}
