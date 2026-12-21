// sm_pages.h - the Style Meter's "Best scores" pages as a Page Provider ("page.StyleMeter", shared/abi/pages_abi.h + page_kit.h).
// EngineFix draws it from the Style Meter's own tab ("Best scores   A: open" after the manifest rows); no other mod hosts it (user
// rules 2 and 12: an edit here rebuilds only Nioh3StyleMeter.dll). Same rows, texts and two-press delete as 2.0.27.
// The score table comes through SmPagesData so the offline test runs the real pages on a fake table.
#ifndef N3_SM_PAGES_H
#define N3_SM_PAGES_H
#include "../shared/page_kit.h"
#include "sm_pages_calc.h"

typedef struct SmPagesData {
    int (*bosses)(void);
    int (*boss)(int i, char* name, int cap);         // name, returns its score count
    int (*text)(int i, int j, char* out, int cap);   // score j of boss i
    int (*show_card)(int i, int j);                  // 1 shown, 0 saved before cards were kept, < 0 failed
    int (*del)(int i, int j);                        // j < 0 = all; > 0 deleted
    void (*log)(const char* fmt, ...);
} SmPagesData;

enum { SMP_PAGE_BOSSES = 1, SMP_PAGE_BOSS = 2 };
enum { SMP_ID_BOSS = 0, SMP_ID_SCORE = 1000, SMP_ID_DELALL = 2000 };
#define SMP_WHITE 0x00DEE9EFu  // EngineFix menu colors without alpha (menu/items.h cWhite ...)
#define SMP_GRAY 0x0098A3AAu
#define SMP_YELLOW 0x0067B5E5u
#define SMP_ORANGE 0x009491F2u
#define SMP_CYAN 0x00B8C4CEu

static SmPagesData g_smp;
static int g_smpBoss = -1, g_smpConfirm = -1;
static N3Pk g_smpKit;

static int SmpBosses(void) { const int n = g_smp.bosses ? g_smp.bosses() : 0; return n < SMP_BOSS_MAX ? n : SMP_BOSS_MAX; }
static int SmpBoss(int i, char* name, int cap) { if (cap > 0) name[0] = 0; return g_smp.boss ? g_smp.boss(i, name, cap) : 0; }
static void SmpLine(int i, int j, char* out, int cap) { if (cap > 0) out[0] = 0; if (g_smp.text) g_smp.text(i, j, out, cap); }

static void SmpRows(N3Pk* k, int page, N3PkSink* s) {
    char nm[96], best[160], lab[160];
    int i, n;
    (void)k;
    if (page == SMP_PAGE_BOSSES) {
        n3pk_title(s, "Best scores (style meter result cards)");
        n = SmpBosses();
        if (!n) n3pk_note(s, SMP_GRAY, "No best scores yet: finish a boss fight with the style meter and the result card on.");
        for (i = 0; i < n; ++i) {
            const int c = SmpBoss(i, nm, sizeof nm);
            SmpLine(i, 0, best, sizeof best);
            SmpScoreBossText(nm, best, c, lab, sizeof lab);
            n3pk_row(s, SMP_ID_BOSS + i, SMP_WHITE, lab, "A: open");
        }
        return;
    }
    n = SmpBoss(g_smpBoss, nm, sizeof nm);
    n3pk_title(s, "Best scores - %s", nm[0] ? nm : "boss");
    for (i = 0; i < n && i < SMP_SCORES; ++i) {
        SmpLine(g_smpBoss, i, best, sizeof best);
        snprintf(lab, sizeof lab, "%d. %s", i + 1, best);
        n3pk_row(s, SMP_ID_SCORE + i, g_smpConfirm == SMP_ID_SCORE + i ? SMP_ORANGE : i == 0 ? SMP_YELLOW : SMP_GRAY, lab, "A: card");
    }
    if (n > 0) n3pk_row(s, SMP_ID_DELALL, g_smpConfirm == SMP_ID_DELALL ? SMP_ORANGE : SMP_GRAY, "Delete all scores of this boss", "A (twice)");
}

static void SmpAct(N3Pk* k, int page, int id, uint32_t a) {
    char nm[96];
    if (page == SMP_PAGE_BOSSES) {
        if (a == N3PG_ACCEPT && id >= SMP_ID_BOSS && id < SMP_ID_BOSS + SMP_BOSS_MAX) { g_smpBoss = id - SMP_ID_BOSS; g_smpConfirm = -1; n3pk_push(k, SMP_PAGE_BOSS); }
        return;
    }
    SmpBoss(g_smpBoss, nm, sizeof nm);
    if (id >= SMP_ID_SCORE && id < SMP_ID_SCORE + SMP_SCORES && a == N3PG_RIGHT) { g_smpConfirm = -1; return; }
    if (id >= SMP_ID_SCORE && id < SMP_ID_SCORE + SMP_SCORES && a == N3PG_ACCEPT) {
        const int rc = g_smp.show_card ? g_smp.show_card(g_smpBoss, id - SMP_ID_SCORE) : -2;
        if (g_smp.log) g_smp.log("STYLE PAGES: Best scores view card %d of %s -> %d", id - SMP_ID_SCORE + 1, nm, rc);
        if (rc == 1) { g_smpConfirm = -1; n3pk_close_menu(k); return; }
        n3pk_toast(k, SMP_YELLOW, rc == 0 ? "This score was saved before cards were kept (before 1.8.48): only the summary is here." : "Could not show that card.");
        return;
    }
    if (id == SMP_ID_DELALL && a != N3PG_ACCEPT) return;
    if ((id >= SMP_ID_SCORE && id < SMP_ID_SCORE + SMP_SCORES && a == N3PG_LEFT) || id == SMP_ID_DELALL) {  // two presses delete
        int j, ok;
        if (g_smpConfirm != id) {
            g_smpConfirm = id;
            if (id == SMP_ID_DELALL) n3pk_toast(k, SMP_ORANGE, "Press A again to delete every score of %s.", nm);
            else n3pk_toast(k, SMP_ORANGE, "Press Left again to delete score %d of %s (Right cancels).", id - SMP_ID_SCORE + 1, nm);
            return;
        }
        g_smpConfirm = -1;
        j = id == SMP_ID_DELALL ? -1 : id - SMP_ID_SCORE;
        ok = g_smp.del && g_smp.del(g_smpBoss, j) > 0;
        if (g_smp.log) g_smp.log("STYLE PAGES: Best scores delete %s of %s -> %s", j < 0 ? "all" : "one", nm, ok ? "ok" : "failed");
        if (!ok) n3pk_toast(k, SMP_YELLOW, "Could not delete that score.");
        else if (j < 0) n3pk_toast(k, SMP_CYAN, "Every score of %s deleted.", nm);
        else n3pk_toast(k, SMP_CYAN, "Score deleted (%s).", nm);
        if (ok && SmpBoss(g_smpBoss, nm, sizeof nm) <= 0) n3pk_pop(k);
    }
}
static const char* SmpHelp(N3Pk* k, int page, int id) {
    (void)k;
    if (page == SMP_PAGE_BOSSES) return "A: this boss's best scores (grade, score out of 7, fight time, hits taken, mod build, date). Kept on this PC only.";
    if (id == SMP_ID_DELALL) return "Deletes all of this boss's best scores (press A twice). Other bosses keep theirs.";
    return "A: show this fight's result card again (A / Enter closes it). Left twice: delete this score (Right cancels).";
}
static const N3PkDef kSmpDef = {SmpRows, SmpAct, SmpHelp, SMP_PAGE_BOSSES};
N3PK_PROVIDER(SmPages, g_smpKit, "StyleMeter", "Best scores")

// Call once from Nioh3Mod_Init. Returns 1 when published (Core v4), 0 = no Core v4 (EngineFix then shows no Best scores row).
static int SmPagesPublish(const Nioh3CoreApi* api, const SmPagesData* d) {
    g_smp = *d;
    n3pk_init(&g_smpKit, &kSmpDef);
    if (!NIOH3_CORE_HAS_V4(api) || !api->svc_publish) return 0;
    return api->svc_publish("page.StyleMeter", N3PAGES_VERSION, &SmPages_provider, (uint32_t)sizeof SmPages_provider, "StyleMeter");
}
#endif
