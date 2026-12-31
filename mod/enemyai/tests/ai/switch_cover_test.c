// switch_cover_test.c - the one switch ([AiMaster] Enable, Shift+U) reaches every part of the mod: each line is the place in the source where that part asks for it. A part that is
// new or rewritten and forgets to ask fails here. What the game does with it is not tested here. Runs in the mod's folder.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static char* Read(const char* f) { char p[200]; snprintf(p, sizeof p, "ai/%s", f); FILE* h = fopen(p, "rb"); if (!h) return 0; fseek(h, 0, SEEK_END); const long n = ftell(h); rewind(h); char* b = calloc((size_t)n + 1, 1); if (b && fread(b, 1, (size_t)n, h) != (size_t)n) b[0] = 0; fclose(h); return b; }
static const struct { const char *what, *file, *has; } kAsk[] = {
    {"attack countdown of yokai bosses, humans and everybody else", "group_ai.h", "static uint64_t h_ga_tick(uint64_t brain, float dt) {\n    if (g_ga_enable) {"},
    {"attack turns", "group_ai.h", "if (!attacking || !g_ga_enable) return o_ga_veto(brain, attacking);"},
    {"the rest of the countdown", "ai_master.h", "InterlockedIncrement(&g_ga_cy_era); g_am_state = on;"},
    {"boss swaps", "boss_swap.h", "const int on = g_bs_on && g_am_state && !AiSession();"},
    {"new field and mission bosses, the company of a swapped one, falls", "field_boss.h", "return (g_fb_on || g_mb_on || g_bs_on) && g_am_state && !g_on.on && !AiSession();"},
    {"... and they leave at once", "field_boss.h", "g_fb_live = FbMay(); if (!g_fb_live) { if (was) { was = 0; FbAllAway("},
    {"... and their company", "field_boss.h", "FwAllAway(\"the overhaul or the rows are off"},
    {"beaten field bosses come back", "field_return.h", "g_fr_latch && g_am_state && !AiSession();"},
    {"enemies on empty ground", "empty_ground.h", "if (!(g_eg_on && g_am_state && !g_on.on && !AiSession()))"},
    {"... and their curse asks for the row", "ai_master.h", "IsInt(g_mw_sec, \"BossCurse\", 1)"},
    {"archers", "archer.h", "return g_am_ready && g_am_state && !g_on.on;"},
    {"... before anything else", "archer.h", "if (!ArOn()) return o_ar(brain);"},
    {"new red attacks", "red_moves.h", "return g_rm_on && g_am_want && lg_on() && !g_on.on;"},
    {"boss markers", "field_map.h", "(g_fb_on || g_mb_on || g_bs_on) && g_am_state"},
    {"ambushes", "ambush.h", "if (!g_ab_on || !g_am_state || !g_el_camps)"},
    {"ambush sites", "ambush_site.h", "if (!g_te_on || !g_am_state || !g_el_camps"},
    {"extra enemies", "elite.h", "g_gv_live = g_el_camps && !g_el_dry && may;"},
    {"jailer oni", "jailer.h", "!g_jo_stock && g_am_state && !AiSession()"},
    {"grudge spirits", "grudge.h", "!g_gr_stock && g_am_state && !AiSession()"},
    {"one burst attack at a time", "burst.h", "if (!g_bu_on || !g_ga_enable || !me) { g_bu_en = 0;"},
    {"standing still", "still.h", "if (!g_stl_ms || !g_ga_enable"},
    {"breaking off", "breakoff.h", "if (!g_bo_on || !g_ga_enable"},
    {"nobody attacks while you cannot be hit", "iframe_tick.h", "if (!g_if_on || !g_ga_enable)"},
    {"spin punish", "spin_punish.h", "if (!g_sp_on || !g_am_state)"},
    {"loop punish", "axe_loop.h", "if (!g_al_on || !g_sp_on || !g_am_state)"},
    {"pursuit", "pursuit_tick.h", "if (!g_pq_enable || !g_pq_ready || !g_am_state"},
};
static const char* kSaved[] = {"g_ga_enable", "g_rx_enable", "g_sq_enable", "g_pr_on", "g_da_on", "g_st_on", "g_el_camps", "g_el_pockets", "g_bx_on", "g_kr_enable", "g_rpn_on", "g_sw_on", "g_mg_on"};   // put to 0 and back by AiMasterApply
int main(void) {
    int bad = 0, n = 0; for (size_t i = 0; i < sizeof kAsk / sizeof kAsk[0]; ++i) { char* b = Read(kAsk[i].file); ++n; if (!b || !strstr(b, kAsk[i].has)) { ++bad; printf("FAIL %s (%s) does not ask for the switch as known\n", kAsk[i].what, kAsk[i].file); } free(b); }
    char* m = Read("ai_master.h"); if (!m) return 1; for (size_t i = 0; i < sizeof kSaved / sizeof kSaved[0]; ++i) { char off[64], on[64]; snprintf(off, sizeof off, "%s = 0;", kSaved[i]); snprintf(on, sizeof on, "%s = g_am_s.", kSaved[i]); ++n; if (!strstr(m, off) || !strstr(m, on)) { ++bad; printf("FAIL %s is not switched off and back\n", kSaved[i]); } }
    free(m); printf("switch_cover: %d checks, %d bad\n", n, bad); return bad != 0; }
