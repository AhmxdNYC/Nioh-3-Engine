// boss_rules_host.h - the Fight options (Bosses tool, shared/abi/bosses_abi.h v6): Training carries them out for the bosses of every mode. The boss
// rules are the tool's values: read each tick into g_cfg_nofin, g_cfg_loot, ... which NfTick, BossTick and h_cond use. The rest (your health, Ki,
// damage, the boss's damage and speed, numbers, Dark Realm) are Training's own settings; the tool only passes the page's changes on to them.
// Training switched off: the rules are the game's own, and the page shows its rows dim. A tool without v6: the values of Training's ini, as before.
// Included by training.c before training_pump.h. The tick runs first in the pump. Test: Nioh3Training/tests/boss_rules_host_test.c.
static const int kTrRulePs[] = {PS_PLAYER_INF_KI, PS_DMG_DEALT, PS_DMG_TAKEN, PS_BOSS_SPEED, PS_BOSS_NUMBERS, PS_DARK_REALM};  // N3_BR_INF_KI .. N3_BR_DARK_REALM
static int g_cfg_run_inf;  // the Fight options' "Boss infinite health", for runs and matches: ini [Practice] BossInfiniteRun, kept until it is switched off
static int TrRuleGet(int rule) {
    if (rule == N3_BR_BOSS_INF) return g_cfg_run_inf;
    if (rule == N3_BR_INF_HEALTH) return g_cfg_cantdie;
    if (rule == N3_BR_INSTANT_RESET) return g_cfg_brs;
    if (rule == N3_BR_NORMAL_DEATH) return g_cfg_normal_death;
    return rule >= N3_BR_INF_KI && rule <= N3_BR_DARK_REALM ? Nioh3Training_PracticeStatGet(kTrRulePs[rule - N3_BR_INF_KI]) : -1;
}
static int TrRuleSet(int rule, int value, int dir) {
    if (rule == N3_BR_BOSS_INF) {
        const int on = dir ? dir > 0 : value != 0;
        if (on == g_cfg_run_inf) return on;
        g_cfg_run_inf = on;
        char ini[MAX_PATH]; TrIniPath(ini);
        const BOOL saved = WritePrivateProfileStringA("Practice", "BossInfiniteRun", on ? "1" : "0", ini);
        Log("Fight options: Boss infinite health %s%s", on ? "ON" : "OFF", saved ? "" : " (not saved: the ini cannot be written)");
        return on;
    }
    if (rule == N3_BR_INF_HEALTH) return Nioh3Training_SetPlayerCantDie(!dir ? value : (g_cfg_cantdie + (dir > 0 ? 1 : 2)) % 3, 1);
    if (rule == N3_BR_INSTANT_RESET) return BrsSet(dir ? !g_cfg_brs : value);
    if (rule == N3_BR_NORMAL_DEATH) return DmSet(dir ? !g_cfg_normal_death : value);
    if (rule < N3_BR_INF_KI || rule > N3_BR_DARK_REALM) return -1;
    const int ps = kTrRulePs[rule - N3_BR_INF_KI];
    return Nioh3Training_PracticeStatSet(ps, dir ? PstStep(ps, Nioh3Training_PracticeStatGet(ps), dir) : value, 1);
}
static const N3BossRulesHost g_trRulesHost = {sizeof(N3BossRulesHost), TrRuleGet, TrRuleSet};
static uint64_t TrRuleBits(void) {  // what Training can do right now
    if (!TrModOn()) return 0;
    uint64_t b = (1ull << N3_BR_OWN) - 1;
    for (int r = N3_BR_INF_HEALTH; r <= N3_BR_DARK_REALM; ++r) if (r != N3_BR_BOSS_SPEED || !PstBossMatchOn()) b |= N3_BR_BIT(r);  // a match and a run have their own speed
    if (g_brs_can >= 0) b |= N3_BR_BIT(N3_BR_INSTANT_RESET);  // boss_reset.h: on this game version
    return b | N3_BR_BIT(N3_BR_BOSS_INF) | N3_BR_BIT(N3_BR_NORMAL_DEATH);
}
static const N3BossesApi* TrRules(void) {  // NULL = no Bosses tool with the Fight options (yet)
    static const N3BossesApi* api; static DWORD at;
    const DWORD now = GetTickCount();
    if (!api && g_rulesIni && (!at || now - at >= 1000)) {
        at = now;
        const N3BossesApi* b = (const N3BossesApi*)N3ToolGet(N3_BOSSES_SVC, 6, N3_BOSSES_DLL);
        if (N3_SVC_HAS(b, N3BossesApi, rules_fix)) {
            const int old[N3_BR_OWN] = {g_cfg_deathblow, g_cfg_nofin, g_cfg_loot, g_cfg_cutscene, g_cfg_fin_timeout, g_cfg_nofin_ms};  // from Training's ini
            const int took = b->rules_carry(old, N3_BR_OWN);
            Log("Fight options: from the Bosses tool%s", took ? ", with the values of Training's ini" : "");
            api = b;
        }
    }
    return api;
}
static void TrRulesTick(void) {
    InterlockedExchange(&g_bv_run, g_cfg_run_inf && TrModOn() && (g_rf.session || TrMatchHeld()));  // boss_vitals_game.h; practice has its own switch for each boss
    static uint64_t told; static DWORD at;
    const N3BossesApi* const b = TrRules();
    if (!b) return;
    const uint64_t bits = TrRuleBits(); const DWORD now = GetTickCount();
    if (bits != told || !at || now - at >= 500) { b->rules_host(&g_trRulesHost, bits); told = bits; at = now; }
    const int on = bits != 0;
    g_cfg_deathblow = on ? b->rule(N3_BR_FINAL_BLOW) : 1;
    g_cfg_nofin = on && b->rule(N3_BR_NO_GRAPPLE);
    g_cfg_loot = on && b->rule(N3_BR_LOOT);
    g_cfg_cutscene = on && b->rule(N3_BR_DEATH_ANIM);
    g_cfg_fin_timeout = b->rule(N3_BR_FINAL_BLOW_MS); g_cfg_nofin_ms = b->rule(N3_BR_COMBO_MS);
}
// a test command: through the tool, so the page shows it
static void TrRulePut(int rule, int value, int* cfg) { const N3BossesApi* const b = TrRules(); if (b) b->rule_set(rule, value, 0); *cfg = value; }
