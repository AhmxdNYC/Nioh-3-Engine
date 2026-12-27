// cf_pages.h - Combat Flow's own page "Weapon slots" ("page.CombatFlow", shared/abi/pages_abi.h + page_kit.h), opened from its tab: the
// weapons 1 to 3 of each style, and below them in short how Cancel and Guardian Spirit are doing.
#ifndef N3_CF_PAGES_H
#define N3_CF_PAGES_H
#include "../shared/page_kit.h"
#include "ew_pages_calc.h"
#include "cn_calc.h"

typedef struct CfPagesData {
    int (*snapshot)(EwSnap* out, int size);              // 1 = ok
    int (*set_ring)(int style, int pos, int bagIdx);     // 1 = saved
    int (*name)(int itemId, char* out, int cap);         // 1 = ok
    void (*status)(int* cnState, int* gs, char* last, int cap);  // CNS_*, GSS_*, the last Guardian Spirit attack and what was done
    void (*log)(const char* fmt, ...);
} CfPagesData;

enum { CFP_PAGE = 1, CFP_ID_STYLE = 1, CFP_ID_POS = 10 };
#define CFP_WHITE  0x00DEE9EFu
#define CFP_DIM    0x007A848Au
#define CFP_YELLOW 0x0067B5E5u
#define CFP_CYAN   0x00B8C4CEu

enum { GSS_OFF, GSS_ON, GSS_WAIT, GSS_NOPLACE, GSS_NOTOOL };
static inline const char* GsStatusText(int s) {
    return s == GSS_ON ? "on" : s == GSS_WAIT ? "starting" : s == GSS_NOPLACE ? "not on this game version" : s == GSS_NOTOOL ? "no speeds, the Combat tool is missing" : "off, as in the game";
}
static inline const char* CnShort(int s) { const char* t = CnTitle(s); return !strncmp(t, "Status: ", 8) ? t + 8 : t; }

static CfPagesData g_cfp;
static EwSnap g_cfpSnap;
static int g_cfpStyle = -1;
static uint32_t g_cfpPick[2][EW_MAXPOS];
static unsigned g_cfpPicking[2];
static N3Pk g_cfpKit;

static int CfpRead(void) {
    if (!g_cfp.snapshot || g_cfp.snapshot(&g_cfpSnap, (int)sizeof g_cfpSnap) != 1) g_cfpSnap.ok = 0;
    return g_cfpSnap.ok == 1;
}
static int CfpStyle(void) { if (g_cfpStyle < 0) g_cfpStyle = EwpFirstStyle(&g_cfpSnap); return g_cfpStyle; }
static void CfpName(int s, uint32_t idx, uint16_t id, char* out, size_t n) {
    char nm[EW_NAME] = "";
    if (id && (!g_cfp.name || g_cfp.name(id, nm, (int)sizeof nm) != 1)) nm[0] = 0;
    EwpPickName(&g_cfpSnap, s, idx, id, nm, out, n);
}

static void CfpRows(N3Pk* k, int page, N3PkSink* out) {
    char lab[64], val[112], nm[EW_NAME + 8];
    int s, p;
    (void)k; (void)page;
    CfpRead();
    s = CfpStyle();
    n3pk_title(out, "Weapon slots");
    snprintf(val, sizeof val, "< %s%s >", EwStyleName(s), g_cfpSnap.ok && g_cfpSnap.style == s ? " (now)" : "");
    n3pk_row(out, CFP_ID_STYLE, CFP_WHITE, "Weapon list for", val);
    for (p = 0; p < EW_MAXPOS; ++p) {
        uint32_t c;
        snprintf(lab, sizeof lab, "Weapon %d%s", p + 1, p < 2 ? " (game slot)" : " (extra)");
        if (!g_cfpSnap.ok) { n3pk_row(out, CFP_ID_POS + p, CFP_DIM, lab, g_cfpSnap.status == EW_SNAP_AWAY ? "(not now)" : "(load a save)"); continue; }
        if (g_cfpPicking[s] >> p & 1) {
            const uint32_t pk = g_cfpPick[s][p];
            CfpName(s, pk, pk == EW_NONE ? 0 : EwpOwnId(&g_cfpSnap, s, pk), nm, sizeof nm);
            snprintf(val, sizeof val, "-> %s  A: set", nm);
            n3pk_row(out, CFP_ID_POS + p, CFP_YELLOW, lab, val);
            continue;
        }
        CfpName(s, g_cfpSnap.ringIdx[s][p], g_cfpSnap.ringId[s][p], nm, sizeof nm);
        EwpPosValue(&g_cfpSnap, s, p, nm, val, sizeof val);
        {
            const uint8_t st = g_cfpSnap.ringState[s][p];
            c = p < 2 ? CFP_DIM : st == EW_ST_OK ? CFP_CYAN : st == EW_ST_EMPTY ? CFP_DIM : CFP_YELLOW;
        }
        n3pk_row(out, CFP_ID_POS + p, c, lab, val);
    }
    if (g_cfp.status) {
        int cnSt = CNS_WAIT, gs = 0; char last[96] = "";
        g_cfp.status(&cnSt, &gs, last, (int)sizeof last);
        n3pk_note(out, CFP_WHITE, "Cancel: %s", CnShort(cnSt));
        if (cnSt != CNS_ON) n3pk_note(out, CFP_DIM, "%s", CnWhy(cnSt, 0));
        n3pk_note(out, CFP_WHITE, "Guardian Spirit: %s", GsStatusText(gs));
        if (last[0]) n3pk_note(out, CFP_CYAN, "Last attack: %s", last);
    }
}

static void CfpAct(N3Pk* k, int page, int id, uint32_t a) {
    int s, p, q;
    uint32_t pick;
    char wn[EW_NAME + 8];
    (void)page;
    CfpRead();
    s = CfpStyle();
    if (id == CFP_ID_STYLE) { g_cfpStyle = s ^ 1; return; }
    p = id - CFP_ID_POS;
    if (p < 0 || p >= EW_MAXPOS) return;
    if (!g_cfpSnap.ok && g_cfpSnap.status == EW_SNAP_AWAY) { n3pk_toast(k, CFP_YELLOW, "You do not have your own weapons now."); return; }
    if (!g_cfpSnap.ok) { n3pk_toast(k, CFP_YELLOW, "Load a save first: the weapon list is read from your inventory."); return; }
    if (p < 2) { n3pk_toast(k, CFP_YELLOW, "Weapons 1 and 2 are your two game slots: change them in the game's equipment menu."); return; }
    if (a == N3PG_LEFT || a == N3PG_RIGHT) {
        const uint32_t cur = (g_cfpPicking[s] >> p & 1) ? g_cfpPick[s][p] : g_cfpSnap.ringIdx[s][p];
        g_cfpPick[s][p] = EwPickStep(cur, a == N3PG_LEFT ? -1 : 1, g_cfpSnap.own[s], g_cfpSnap.nown[s], g_cfpSnap.ringIdx[s], p);
        g_cfpPicking[s] |= 1u << p;
        return;
    }
    if (!(g_cfpPicking[s] >> p & 1)) { n3pk_toast(k, CFP_YELLOW, "Pick a weapon with Left / Right first, then A."); return; }
    pick = g_cfpPick[s][p];
    q = g_cfp.set_ring ? g_cfp.set_ring(s, p, pick == EW_NONE ? -1 : (int)pick) : -1;
    if (q == 1) g_cfpPicking[s] &= ~(1u << p);
    CfpName(s, pick, pick == EW_NONE ? 0 : EwpOwnId(&g_cfpSnap, s, pick), wn, sizeof wn);
    if (g_cfp.log) g_cfp.log("COMBAT FLOW PAGE: %s weapon %d = %s (bag %d) -> %d", EwStyleName(s), p + 1, wn, pick == EW_NONE ? -1 : (int)pick, q);
    if (q == 1) n3pk_toast(k, CFP_CYAN, "%s extra weapon: %s. Saved.", EwStyleName(s), wn);
    else n3pk_toast(k, CFP_YELLOW, "Busy, try again in a moment.");
}

static const char* CfpHelp(N3Pk* k, int page, int id) {
    (void)k; (void)page;
    if (id == CFP_ID_STYLE) return "Which list the rows below show: Samurai or Ninja. Each style has its own weapons.";
    return "Weapons 1 / 2: your two game slots (change in game menu). Weapon 3: Left / Right picks a weapon, A sets it.";
}

static const N3PkDef kCfpDef = {CfpRows, CfpAct, CfpHelp, CFP_PAGE};
N3PK_PROVIDER(CfPages, g_cfpKit, "CombatFlow", "Weapon slots")

static int CfPagesPublish(const Nioh3CoreApi* api, const CfPagesData* d) {
    g_cfp = *d;
    n3pk_init(&g_cfpKit, &kCfpDef);
    if (!NIOH3_CORE_HAS_V4(api) || !api->svc_publish) return 0;
    return api->svc_publish("page.CombatFlow", N3PAGES_VERSION, &CfPages_provider, (uint32_t)sizeof CfPages_provider, "CombatFlow");
}

#endif  // N3_CF_PAGES_H
