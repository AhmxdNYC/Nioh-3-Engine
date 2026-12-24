// user 2026-12-23 Shift + M boss move list panel (mod/shared/move_list_panel.h), offline: plans file parse, which moves are listed
// and on which state page, sort, paging / follow, the facts text. Demon of Pride numbers from boss_ai_scripts.py --plans.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
#include "../../shared/move_list_panel.h"
#include "../../shared/move_list_menu.h"
static MsTable T; static MlpPlans P; static MlpItem it[MLP_ITEMS];
int main(void) {
    const char* plans =
        "chr\taction_id\thits\tdmg_pct\tred\tweight\trecast_frames\tdist_min\tdist_max\tscript\tboss\r\n"
        "810814\t0x4E54\t5\t142\t0\t450\t300\t-1\t-1\t1\tDemon of Pride\r\n"
        "810814\t0x4E84\t1\t34\t0\t11\t30\t-1\t-1\t1\tDemon of Pride\r\n"
        "810814\t0x4EE8\t5\t150\t0\t450\t300\t-1\t-1\t2\tDemon of Pride\r\n"
        "810814\t0x4E8E\t1\t52\t1\t15\t300\t-1\t-1\t1\tDemon of Pride\r\n"
        "810814\t0x4EDE\t1\t60\t1\t20\t0\t-1\t600\t1\tDemon of Pride\r\n"
        "810814\t0x4E54\t9\t9\t0\t9\t9\t-1\t-1\t1\tdup ignored\r\n"
        "bad line\r\n"
        "16102\t0x4E30\t3\t90\t0\t100\t120\t200\t1100\t1\tMinamoto no Yoritomo\r\n";
    assert(MlpLoadText(&P, plans) == 6);
    assert(P.nb == 2 && !strcmp(MlpBossName(&P, 810814), "Demon of Pride") && !strcmp(MlpBossName(&P, 16102), "Minamoto no Yoritomo"));
    const MlpPlan* pl = MlpPlanFind(&P, 810814, 0x4E54); assert(pl && pl->hits == 5 && pl->weight == 450 && pl->recast == 300 && pl->dmin == -1 && !pl->red);
    assert(MlpPlanFind(&P, 810814, 0x4E8E)->red == 1 && MlpPlanFind(&P, 810814, 0x4EE8)->script == MS_SCRIPT_LOW);
    // moves file: names, script, seen counts, an unused row (9), an extra layer (phase 2), a phase change (phase 1)
    const char* moves =
        "chr\taction_id\tregular\tdark_realm\tlow_hp\tms_total\thp_min_pct\tphase\tscript\tname\r\n"
        "810814\t0x4E54\t300\t40\t8\t0\t0\t0\t1\tLong 5-hit combo\r\n"
        "810814\t0x4E84\t212\t34\t2\t0\t0\t0\t1\tHeavy strike\r\n"
        "810814\t0x4EE8\t0\t0\t20\t0\t0\t0\t2\tLong 5-hit combo (blue fire)\r\n"
        "810814\t0x4EDE\t1\t15\t2\t0\t0\t0\t1\tRed unblockable\r\n"
        "810814\t0x4E42\t0\t0\t0\t0\t0\t1\t0\tTransform roar\r\n"
        "810814\t0x7530\t0\t0\t9\t0\t0\t2\t0\tBlue projectiles\r\n"
        "810814\t0x1111\t5\t0\t0\t0\t0\t0\t9\tHit reaction\r\n"
        "810814\t0x2222\t5\t0\t0\t0\t0\t0\t0\tSeen, no script\r\n";
    assert(MsLoadText(&T, moves) == 8);
    // pages: regular = 0x4E54, 0x4E84, 0x4E8E (plan only), 0x4E42 (phase change); Dark Realm = 0x4EDE (seen mostly there); Low HP = 0x4EE8
    int n = MlpBuild(&T, &P, 810814, MS_REG, it, MLP_ITEMS);
    assert(n == 4);
    assert(it[0].id == 0x4E54 && it[1].id == 0x4E8E && it[2].id == 0x4E84 && it[3].id == 0x4E42);  // weight 450, 15, 11, then 0
    assert(it[1].ms == 0 && it[1].pl);  // plan row the moves file does not hold
    assert(MlpBuild(&T, &P, 810814, MS_DARK, it, MLP_ITEMS) == 1 && it[0].id == 0x4EDE);
    assert(MlpBuild(&T, &P, 810814, MS_LOW, it, MLP_ITEMS) == 1 && it[0].id == 0x4EE8);
    assert(MlpFind(it, 1, 0x7530) < 0 && MlpFind(it, 1, 0x1111) < 0);
    n = MlpBuild(&T, &P, 810814, -1, it, MLP_ITEMS);  // every page, in page order
    assert(n == 6 && it[0].state == MS_REG && it[4].state == MS_DARK && it[5].state == MS_LOW);
    assert(MlpFind(it, n, 0x2222) < 0);  // boss with script data: unscripted seen rows are not listed
    // a boss without any script data lists what was seen
    MsRecord(&T, 4242, 0x10, MS_REG, 100, 0); MsRecord(&T, 4242, 0x11, MS_REG, 100, 0); MsRecord(&T, 4242, 0x11, MS_REG, 100, 0);
    n = MlpBuild(&T, &P, 4242, MS_REG, it, MLP_ITEMS); assert(n == 2 && it[0].id == 0x11);  // seen twice first
    assert(MlpCount(&T, &P, 999, -1) == 0);
    // page switching skips empty pages
    { int c[MS_N] = {4, 0, 1}; assert(MlpNextPage(c, MS_REG) == MS_LOW && MlpNextPage(c, MS_LOW) == MS_REG); int d[MS_N] = {3, 0, 0}; assert(MlpNextPage(d, MS_REG) == MS_REG); }
    // paging: follow keeps the current move on screen; a paging key stops following and clamps
    MlpView v = {MS_REG, 0, 1};
    MlpClamp(&v, 40, 16, 20); assert(v.top == 5);
    MlpClamp(&v, 40, 16, 2); assert(v.top == 2);
    MlpScroll(&v, 40, 16, 1); assert(!v.follow && v.top == 17);
    MlpScroll(&v, 40, 16, 1); assert(v.top == 24);  // clamped to n - rows
    MlpScroll(&v, 40, 16, -1); MlpScroll(&v, 40, 16, -1); assert(v.top == 0);
    MlpClamp(&v, 40, 16, 39); assert(v.top == 0);  // not following: stays
    v.top = 9; MlpClamp(&v, 5, 16, -1); assert(v.top == 0);
    // text
    char b[128];
    n = MlpBuild(&T, &P, 810814, MS_REG, it, MLP_ITEMS);
    MlpName(&it[0], b, sizeof b); assert(!strcmp(b, "Long 5-hit combo"));
    MlpFacts(&it[0], b, sizeof b); assert(!strcmp(b, "5 hits  wt 450  cd 5.0 s  seen 348"));
    MlpName(&it[1], b, sizeof b); assert(!strcmp(b, "1-hit attack"));
    MlpFacts(&it[1], b, sizeof b); assert(!strcmp(b, "1 hit  RED  wt 15  cd 5.0 s"));
    MlpFacts(&it[3], b, sizeof b); assert(!strcmp(b, "phase change"));
    MlpBuild(&T, &P, 810814, MS_DARK, it, MLP_ITEMS); MlpFacts(&it[0], b, sizeof b); assert(!strcmp(b, "1 hit  RED  wt 20  <6.0 m  seen 18"));
    MlpBuild(&T, &P, 16102, MS_REG, it, MLP_ITEMS); MlpFacts(&it[0], b, sizeof b); assert(!strcmp(b, "3 hits  wt 100  cd 2.0 s  2.0-11.0 m"));
    MlpName(&it[0], b, sizeof b); assert(!strcmp(b, "3-hit attack"));
    {  // v2 menu page: state page stepping skips empty pages, both directions, wraps; no pages = stays
        static MlmSnap m; memset(&m, 0, sizeof m);
        m.n[MS_REG] = 31; m.n[MS_DARK] = 0; m.n[MS_LOW] = 14;
        assert(MlmStep(&m, MS_REG, 1) == MS_LOW && MlmStep(&m, MS_LOW, 1) == MS_REG);
        assert(MlmStep(&m, MS_REG, -1) == MS_LOW && MlmStep(&m, MS_LOW, -1) == MS_REG);
        m.n[MS_DARK] = 2; assert(MlmStep(&m, MS_REG, 1) == MS_DARK && MlmStep(&m, MS_REG, -1) == MS_LOW);
        memset(m.n, 0, sizeof m.n); assert(MlmStep(&m, MS_DARK, 1) == MS_DARK);
        assert(sizeof(MlmRow) == 120 && MLM_PAGES == MS_N);
    }
    puts("move_list_panel_test OK");
    return 0;
}
