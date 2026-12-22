// ew_pages.h - the Extra Weapons "Weapon slots" page as a Page Provider ("page.ExtraWeapons", shared/abi/pages_abi.h + page_kit.h).
// The mod menu draws it from the Extra Weapons' own tab ("Weapon slots   A: open" after the manifest rows); no other mod hosts it (user
// rules 2 and 12: an edit here rebuilds only Nioh3ExtraWeapons.dll). Rows and texts as 2.0.27's page: the Samurai / Ninja list,
// weapons 1 and 2 (the game slots, shown only) and weapon 3 (Left / Right picks one of your weapons, A sets it).
// The weapon calls come through EwPagesData so the offline test runs the real page on a fake snapshot.
#ifndef N3_EW_PAGES_H
#define N3_EW_PAGES_H
#include "../shared/page_kit.h"
#include "ew_pages_calc.h"

typedef struct EwPagesData {
    int (*snapshot)(EwSnap* out, int size);              // 1 = ok
    int (*set_ring)(int style, int pos, int bagIdx);     // 1 = saved
    int (*name)(int itemId, char* out, int cap);         // 1 = ok
    void (*log)(const char* fmt, ...);
} EwPagesData;

enum { EWP_PAGE = 1, EWP_ID_STYLE = 1, EWP_ID_POS = 10 };
#define EWP_WHITE 0x00DEE9EFu  // mod menu colors without alpha (menu/items.h)
#define EWP_DIM 0x007A848Au
#define EWP_YELLOW 0x0067B5E5u
#define EWP_CYAN 0x00B8C4CEu

static EwPagesData g_ewp;
static EwSnap g_ewpSnap;
static int g_ewpStyle = -1;
static uint32_t g_ewpPick[2][EW_MAXPOS];
static unsigned g_ewpPicking[2];
static N3Pk g_ewpKit;

static int EwpRead(void) {
    if (!g_ewp.snapshot || g_ewp.snapshot(&g_ewpSnap, (int)sizeof g_ewpSnap) != 1) g_ewpSnap.ok = 0;
    return g_ewpSnap.ok == 1;
}
static int EwpStyle(void) { if (g_ewpStyle < 0) g_ewpStyle = EwpFirstStyle(&g_ewpSnap); return g_ewpStyle; }
static void EwpName(int s, uint32_t idx, uint16_t id, char* out, size_t n) {
    char nm[EW_NAME] = "";
    if (id && (!g_ewp.name || g_ewp.name(id, nm, (int)sizeof nm) != 1)) nm[0] = 0;
    EwpPickName(&g_ewpSnap, s, idx, id, nm, out, n);
}

static void EwpRows(N3Pk* k, int page, N3PkSink* out) {
    char lab[64], val[112], nm[EW_NAME + 8];
    int s, p;
    (void)k; (void)page;
    EwpRead();
    s = EwpStyle();
    n3pk_title(out, "Weapon slots");
    snprintf(val, sizeof val, "< %s%s >", EwStyleName(s), g_ewpSnap.ok && g_ewpSnap.style == s ? " (now)" : "");
    n3pk_row(out, EWP_ID_STYLE, EWP_WHITE, "Weapon list for", val);
    for (p = 0; p < EW_MAXPOS; ++p) {
        uint32_t c;
        snprintf(lab, sizeof lab, "Weapon %d%s", p + 1, p < 2 ? " (game slot)" : " (extra)");
        if (!g_ewpSnap.ok) { n3pk_row(out, EWP_ID_POS + p, EWP_DIM, lab, "(load a save)"); continue; }
        if (g_ewpPicking[s] >> p & 1) {
            const uint32_t pk = g_ewpPick[s][p];
            EwpName(s, pk, pk == EW_NONE ? 0 : EwpOwnId(&g_ewpSnap, s, pk), nm, sizeof nm);
            snprintf(val, sizeof val, "-> %s  A: set", nm);
            n3pk_row(out, EWP_ID_POS + p, EWP_YELLOW, lab, val);
            continue;
        }
        EwpName(s, g_ewpSnap.ringIdx[s][p], g_ewpSnap.ringId[s][p], nm, sizeof nm);
        EwpPosValue(&g_ewpSnap, s, p, nm, val, sizeof val);
        {
            const uint8_t st = g_ewpSnap.ringState[s][p];
            c = p < 2 ? EWP_DIM : st == EW_ST_OK ? EWP_CYAN : st == EW_ST_EMPTY ? EWP_DIM : EWP_YELLOW;
        }
        n3pk_row(out, EWP_ID_POS + p, c, lab, val);
    }
}
static void EwpAct(N3Pk* k, int page, int id, uint32_t a) {
    int s, p, q;
    uint32_t pick;
    char wn[EW_NAME + 8];
    (void)page;
    EwpRead();
    s = EwpStyle();
    if (id == EWP_ID_STYLE) { g_ewpStyle = s ^ 1; return; }
    p = id - EWP_ID_POS;
    if (p < 0 || p >= EW_MAXPOS) return;
    if (!g_ewpSnap.ok) { n3pk_toast(k, EWP_YELLOW, "Load a save first: the weapon list is read from your inventory."); return; }
    if (p < 2) { n3pk_toast(k, EWP_YELLOW, "Weapons 1 and 2 are your two game slots: change them in the game's equipment menu."); return; }
    if (a == N3PG_LEFT || a == N3PG_RIGHT) {
        const uint32_t cur = (g_ewpPicking[s] >> p & 1) ? g_ewpPick[s][p] : g_ewpSnap.ringIdx[s][p];
        g_ewpPick[s][p] = EwPickStep(cur, a == N3PG_LEFT ? -1 : 1, g_ewpSnap.own[s], g_ewpSnap.nown[s], g_ewpSnap.ringIdx[s], p);
        g_ewpPicking[s] |= 1u << p;
        return;
    }
    if (!(g_ewpPicking[s] >> p & 1)) { n3pk_toast(k, EWP_YELLOW, "Pick a weapon with Left / Right first, then A."); return; }
    pick = g_ewpPick[s][p];
    q = g_ewp.set_ring ? g_ewp.set_ring(s, p, pick == EW_NONE ? -1 : (int)pick) : -1;
    if (q == 1) g_ewpPicking[s] &= ~(1u << p);
    EwpName(s, pick, pick == EW_NONE ? 0 : EwpOwnId(&g_ewpSnap, s, pick), wn, sizeof wn);
    if (g_ewp.log) g_ewp.log("EXTRA WEAPONS PAGE: %s weapon %d = %s (bag %d) -> %d", EwStyleName(s), p + 1, wn, pick == EW_NONE ? -1 : (int)pick, q);
    if (q == 1) n3pk_toast(k, EWP_CYAN, "%s extra weapon: %s. Saved.", EwStyleName(s), wn);
    else n3pk_toast(k, EWP_YELLOW, "Busy, try again in a moment.");
}
static const char* EwpHelp(N3Pk* k, int page, int id) {
    (void)k; (void)page;
    if (id == EWP_ID_STYLE) return "Which list the rows below show: Samurai or Ninja. Each style has its own weapons.";
    return "Weapons 1 / 2: your two game slots (change them in the game's equipment menu). Weapon 3: Left / Right picks one of your weapons (or empty), A sets it.";
}
static const N3PkDef kEwpDef = {EwpRows, EwpAct, EwpHelp, EWP_PAGE};
N3PK_PROVIDER(EwPages, g_ewpKit, "ExtraWeapons", "Weapon slots")

// Call once from Nioh3Mod_Init. Returns 1 when published (Core v4), 0 = no Core v4 (the mod menu then shows no Weapon slots row).
static int EwPagesPublish(const Nioh3CoreApi* api, const EwPagesData* d) {
    g_ewp = *d;
    n3pk_init(&g_ewpKit, &kEwpDef);
    if (!NIOH3_CORE_HAS_V4(api) || !api->svc_publish) return 0;
    return api->svc_publish("page.ExtraWeapons", N3PAGES_VERSION, &EwPages_provider, (uint32_t)sizeof EwPages_provider, "ExtraWeapons");
}
#endif
