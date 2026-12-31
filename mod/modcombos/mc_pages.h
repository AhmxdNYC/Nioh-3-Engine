// mc_pages.h - the Mod Combos tab as a Page Provider ("page.ModCombos", shared/page_kit.h): "All combos", then a row per combo of
// Core's list, its settings right below it; first the combos that work now, then those that need another mod. The title is the tab's own name, so the menu shows this page as the tab (tools/menu/menu/actions.h, OwnPageIsTab).
#ifndef MC_PAGES_H
#define MC_PAGES_H
#include "../shared/page_kit.h"
#include "mc_calc.h"

#define MC_WHITE 0x00DEE9EFu
#define MC_DIM 0x007A848Au

typedef struct McPageData {
    int (*count)(void);
    int (*get)(int i, N3ComboInfo* out);   // 1 = filled
    int (*own)(int i);                     // the player's choice for this combo
    int (*all)(void);
    void (*set)(int i, int on);            // i = -1: all combos. Live at once, saved by the mod's own thread
    const char* (*help)(int i);            // what the combo's own switch says, "" = nothing
    int (*setting_count)(void);
    const N3ComboSetting* (*setting)(int k);
    int (*value)(int k);
    void (*put)(int k, int v);
} McPageData;
static McPageData g_mcp;

enum { MCP_SETTING = 4096 };  // row ids: 0 = all combos, i + 1 = combo i, MCP_SETTING + k = setting k

static void McpCombo(N3PkSink* s, int i, const N3ComboInfo* c, int all) {
    const uint32_t color = all && McReady(c) ? MC_WHITE : MC_DIM;
    char line[MC_ROW], value[40];
    McRowText(c, g_mcp.own(i), all, line);
    n3pk_row(s, i + 1, color, line, NULL);
    for (int k = 0; k < g_mcp.setting_count(); ++k) {
        const N3ComboSetting* const t = g_mcp.setting(k);
        if (McCmp(t->mod, c->mod) || McCmp(t->partner, c->partner)) continue;
        snprintf(line, sizeof line, "  %.48s", t->label);
        McSettingText(t, g_mcp.value(k), value, (int)sizeof value);
        n3pk_row(s, MCP_SETTING + k, color, line, value);
    }
}
static void McpRows(N3Pk* k, int page, N3PkSink* s) {
    const int all = g_mcp.all(), n = g_mcp.count();
    (void)k; (void)page;
    n3pk_title(s, "Mod Combos");
    n3pk_row(s, 0, MC_WHITE, "All combos", all ? "[ON]" : "[OFF]");
    for (int ready = 1; ready >= 0; --ready) {
        int head = 0;
        for (int i = 0; i < n; ++i) {
            N3ComboInfo c = {sizeof c};
            if (!g_mcp.get(i, &c) || McReady(&c) != ready) continue;
            if (!head++) n3pk_section(s, ready ? "Combos" : "Needs another mod");
            McpCombo(s, i, &c, all);
        }
    }
    n3pk_reset_row(s, k, 1);
}
static void McpAct(N3Pk* k, int page, int id, uint32_t a) {
    (void)k; (void)page;
    if (id >= MCP_SETTING) {
        const int now = g_mcp.value(id - MCP_SETTING), v = McSettingStep(g_mcp.setting(id - MCP_SETTING), now, a == N3PG_LEFT ? -1 : a == N3PG_RIGHT ? 1 : 0);
        if (v != now) g_mcp.put(id - MCP_SETTING, v);
        return;
    }
    const int now = id ? g_mcp.own(id - 1) : g_mcp.all(), on = a == N3PG_LEFT ? 0 : a == N3PG_RIGHT ? 1 : !now;
    if (on != now) g_mcp.set(id - 1, on);
}
static const char* McpHelp(N3Pk* k, int page, int id) {  // under the kit's lock
    static char text[480];
    char why[96];
    N3ComboInfo c = {sizeof c};
    const char* own;
    (void)k; (void)page;
    if (!id) return "Turns every bonus between two mods on or off. Your choice for each combo stays. The mods themselves go on as before.";
    if (id >= MCP_SETTING) {
        snprintf(text, sizeof text, "%s Left / Right: change, A: default.", g_mcp.setting(id - MCP_SETTING)->help);
        return text;
    }
    if (!g_mcp.get(id - 1, &c)) return "";
    own = g_mcp.help(id - 1);
    McWhy(&c, why, (int)sizeof why);
    if (*own) {  // it says what the combo does itself, and the footer has room for one of the two
        snprintf(text, sizeof text, "%s%s%s", why[0] ? why : g_mcp.all() ? "" : "All combos is off", why[0] || !g_mcp.all() ? ". " : "", own);
        return text;
    }
    snprintf(text, sizeof text, "%c%s. %s%sOff takes away only this bonus, both mods go on as before.", *c.text >= 'a' && *c.text <= 'z' ? *c.text - 32 : *c.text, *c.text ? c.text + 1 : "",
             why[0] ? why : g_mcp.all() ? "" : "All combos is off", why[0] || !g_mcp.all() ? ". " : "");
    return text;
}
static const N3PkDef kMcpDef = {McpRows, McpAct, McpHelp, 0};
static N3Pk g_mcpKit;
N3PK_PROVIDER(McPages, g_mcpKit, "ModCombos", "Mod Combos")
#endif
