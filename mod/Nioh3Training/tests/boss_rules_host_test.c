// boss_rules_host_test.c - Training's side of the Fight options (training/boss_rules_host.h) against a stand-in Bosses tool (its own table: tools/bosses/tests/rules_calc_test.c):
// the ini values go over once, the rules arrive in Training's settings each tick, off = the game's own, a match keeps its own speed. No game.
// Build: py -m ziglang cc -target x86_64-windows-gnu tests/boss_rules_host_test.c -o build/boss_rules_host_test.exe
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/bosses_abi.h"
#include "../../practice/practice_stats.h"
static int g_cfg_deathblow = 0, g_cfg_nofin = 1, g_cfg_loot = 1, g_cfg_cutscene = 0, g_cfg_fin_timeout = 7000, g_cfg_nofin_ms = 900, g_cfg_cantdie = 0, g_rulesIni, g_on = 1, g_match, g_asked;
static int g_ps[PS_N];
static int Nioh3Training_PracticeStatGet(int w) { return g_ps[w]; }
static int Nioh3Training_PracticeStatSet(int w, int v, int p) { (void)p; return g_ps[w] = PstClamp(w, v); }
static int Nioh3Training_SetPlayerCantDie(int v, int p) { (void)p; return g_cfg_cantdie = v; }
static int g_cfg_brs, g_brs_can;
static int BrsSet(int on) { return g_cfg_brs = on != 0; }
static int g_cfg_normal_death; static int DmSet(int on) { return g_cfg_normal_death = on != 0; }
static int TrModOn(void) { return g_on; }
static struct { int session; } g_rf; static int g_held; static int TrMatchHeld(void) { return g_held; }
static volatile LONG g_bv_run;
static int PstBossMatchOn(void) { return g_match; }
static void TrIniPath(char ini[MAX_PATH]) { GetFullPathNameA("build\\boss_rules_host_test.ini", MAX_PATH, ini, NULL); }
static int IniInf(void) { char ini[MAX_PATH]; TrIniPath(ini); return GetPrivateProfileIntA("Practice", "BossInfiniteRun", -1, ini); }
static void Log(const char* f, ...) { (void)f; }
static const int kDef[N3_BR_OWN] = {1, 0, 0, 0, 6000, 1000};
static int g_v[N3_BR_OWN], g_saved, g_fixed;
static uint64_t g_bits;
static const N3BossRulesHost* g_host;
static uint64_t TReady(void) { return g_bits; }
static int TRule(int r) { return r < N3_BR_OWN ? (g_fixed ? kDef[r] : g_v[r]) : (g_bits & N3_BR_BIT(r)) ? g_host->get(r) : -1; }
static int TSet(int r, int v, int d) { return r < N3_BR_OWN ? (g_v[r] = v) : g_host->set(r, v, d); }
static void THost(const N3BossRulesHost* h, uint64_t bits) { g_host = h; g_bits = bits; }
static int TCarry(const int* v, int n) { const int took = !g_saved; if (took) for (int r = 0; r < n; ++r) g_v[r] = v[r]; g_saved = 1; return took; }
static void TFix(const char* w, int on) { (void)w; g_fixed = on; }
static N3BossesApi g_api;
static const void* ToolGet(void) { ++g_asked; return &g_api; }
#define N3ToolGet(svc, ver, dll) ToolGet()
#include "../../training/boss_rules_host.h"
static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main(void) {
    g_api.hdr.size = sizeof g_api; g_api.hdr.version = N3_BOSSES_VERSION;
    g_api.rule = TRule; g_api.rule_set = TSet; g_api.rules_ready = TReady; g_api.rules_host = THost; g_api.rules_carry = TCarry; g_api.rules_fix = TFix;
    for (int i = 0; i < PS_N; ++i) g_ps[i] = PstDefault(i);
    TrRulesTick(); CHECK(!g_asked && g_cfg_loot == 1);  // before the ini is read: nothing goes over
    g_rulesIni = 1; TrRulesTick();
    CHECK(TRule(N3_BR_FINAL_BLOW) == 0 && TRule(N3_BR_NO_GRAPPLE) == 1 && TRule(N3_BR_LOOT) == 1 && TRule(N3_BR_DEATH_ANIM) == 0 && TRule(N3_BR_FINAL_BLOW_MS) == 7000 && TRule(N3_BR_COMBO_MS) == 900);
    CHECK(g_cfg_deathblow == 0 && g_cfg_nofin == 1 && g_cfg_loot == 1 && g_cfg_fin_timeout == 7000);
    TSet(N3_BR_LOOT, 0, 0); TSet(N3_BR_FINAL_BLOW, 1, 0); TrRulesTick(); CHECK(!g_cfg_loot && g_cfg_deathblow == 1);
    TrRulePut(N3_BR_NO_GRAPPLE, 0, &g_cfg_nofin); CHECK(!g_cfg_nofin && TRule(N3_BR_NO_GRAPPLE) == 0);
    // Training's own settings through the page
    CHECK(TSet(N3_BR_DAMAGE, 0, 1) == g_ps[PS_DMG_DEALT] && g_ps[PS_DMG_DEALT] > 100 && TRule(N3_BR_DAMAGE) == g_ps[PS_DMG_DEALT]);
    CHECK(TSet(N3_BR_BOSS_DAMAGE, 50, 0) == 50 && g_ps[PS_DMG_TAKEN] == 50 && TSet(N3_BR_INF_KI, 1, 0) == 1 && g_ps[PS_PLAYER_INF_KI] == 1);
    CHECK(TSet(N3_BR_NUMBERS, 1, 0) == 1 && g_ps[PS_BOSS_NUMBERS] == 1 && TSet(N3_BR_DARK_REALM, 1, 0) == 1 && g_ps[PS_DARK_REALM] == 1 && TSet(N3_BR_BOSS_SPEED, 80, 0) == 80 && g_ps[PS_BOSS_SPEED] == 80);
    CHECK(TSet(N3_BR_INF_HEALTH, 0, 1) == 1 && TSet(N3_BR_INF_HEALTH, 0, 1) == 2 && TSet(N3_BR_INF_HEALTH, 0, 1) == 0 && TSet(N3_BR_INF_HEALTH, 0, -1) == 2);
    CHECK(TReady() & N3_BR_BIT(N3_BR_BOSS_SPEED)); g_match = 1; TrRulesTick(); CHECK(!(TReady() & N3_BR_BIT(N3_BR_BOSS_SPEED)) && (TReady() & N3_BR_BIT(N3_BR_DAMAGE)));
    CHECK((TReady() & N3_BR_BIT(N3_BR_INSTANT_RESET)) && TRule(N3_BR_INSTANT_RESET) == 0 && TSet(N3_BR_INSTANT_RESET, 0, 1) == 1 && TRule(N3_BR_INSTANT_RESET) == 1);
    CHECK(TSet(N3_BR_INSTANT_RESET, 0, 0) == 0); g_brs_can = -1; TrRulesTick(); CHECK(!(TReady() & N3_BR_BIT(N3_BR_INSTANT_RESET))); g_brs_can = 1; TrRulesTick();  // no row on such a version
    CHECK((TReady() & N3_BR_BIT(N3_BR_NORMAL_DEATH)) && TRule(N3_BR_NORMAL_DEATH) == 0 && TSet(N3_BR_NORMAL_DEATH, 0, 1) == 1 && TRule(N3_BR_NORMAL_DEATH) == 1 && TSet(N3_BR_NORMAL_DEATH, 0, 0) == 0);
    { char ini[MAX_PATH]; TrIniPath(ini); DeleteFileA(ini); }
    // Boss infinite health: saved at each change; only in a run or a match, at once on and off, gone with Training's switch
    CHECK((TReady() & N3_BR_BIT(N3_BR_BOSS_INF)) && TRule(N3_BR_BOSS_INF) == 0 && TSet(N3_BR_BOSS_INF, 1, 0) == 1 && IniInf() == 1); TrRulesTick(); CHECK(!g_bv_run);
    g_rf.session = 1; TrRulesTick(); CHECK(g_bv_run == 1); CHECK(TSet(N3_BR_BOSS_INF, 0, -1) == 0 && IniInf() == 0); TrRulesTick(); CHECK(!g_bv_run);
    CHECK(TSet(N3_BR_BOSS_INF, 0, 1) == 1); g_rf.session = 0; g_held = 1; TrRulesTick(); CHECK(g_bv_run == 1); g_on = 0; TrRulesTick(); CHECK(!g_bv_run); g_on = 1; g_held = 0; TSet(N3_BR_BOSS_INF, 0, 0); TrRulesTick();
    // a mode that fixes the rules: the game's own, and the player's values come back
    TSet(N3_BR_LOOT, 1, 0); TFix("run", 1); TrRulesTick(); CHECK(!g_cfg_loot); TFix("run", 0); TrRulesTick(); CHECK(g_cfg_loot == 1);
    // Training off: the game's own rules, the page's rows dim, the values stay
    g_on = 0; TrRulesTick(); CHECK(!TReady() && g_cfg_deathblow == 1 && !g_cfg_loot && !g_cfg_nofin && TRule(N3_BR_LOOT) == 1);
    printf("boss_rules_host_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
