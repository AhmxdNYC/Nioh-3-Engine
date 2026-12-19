// rush_debug.h - Boss Rush dev-test text (2.0.16-test8, user 01:03 "some whatever ui on screen ... for dev testing"): Training's live
// side of the RushDebugHud block (Boss Rematch [BossRush] RushDebugHud = 1 adds its own run lines and sends the block to EngineFix,
// which draws it with the overlay's text, left side, mid-height). Read only: nothing here changes the fight. Included last in training.c.
// Boss level: not read (no level field is reverse-engineered on the actor); shown as '?'.
// out: lines separated by '\n'. Returns the length (0 = no buffer).
N3T_API int Nioh3Training_RushDebug(char* out, int n) {
    if (!out || n <= 0) return 0;
    out[0] = 0;
    N3RushCfg c; AcquireSRWLockShared(&g_rush_lock); c = g_rush_in; ReleaseSRWLockShared(&g_rush_lock);
    const int live = g_rush_live != 0;
    uint64_t hc = 0, hm = 0; uint32_t chr = 0; float kc = 0, km = 0;
    for (int s = 0; s < BV_SLOTS; ++s) if (g_bv_live[s].live && g_bv_live[s].hm) { hc = g_bv_live[s].hc; hm = g_bv_live[s].hm; chr = g_bv_live[s].chr; kc = g_bv_live[s].kc; km = g_bv_live[s].km; break; }
    uint64_t pc = 0, pm = 0; PlayerHp(&pc, &pm);
    // the cancel counts are kept inside Nioh3EnemyAI.dll (no export); its gate report logs them per boss. Shown here: what Training sent.
    const int gChance = (int)g_ea_gate_chance_sent, gCd = (int)g_ea_gate_cd_sent, gOk = (int)g_ea_gate_ok_sent;
    const int toBoss = live ? (int)g_rush_toBoss : 100;
    const int cd = g_cfg_cantdie;
    int k = snprintf(out, (size_t)n,
        "boss chr %u lvl %d->%d HP %llu/%llu (%d%%) Ki %.0f/%.0f | max HP %llu (own level %s), learned base %llu, health %d%%, hits x%d.%02d\n"
        "boss dmg %d%% | speed %d%% (%s) base %d%% | modifiers %s\n"
        "cancel %d%% cd %dms (%s) | counts: EnemyAI log gate report\n"
        "player HP %llu/%llu | inf health %s | NoDeath %d (now %d) | %s",
        chr, g_rhp.lvlFrom, g_rhp.lvlTo, hc, hm, hm ? (int)(hc * 100 / hm) : 0, kc, km, (unsigned long long)g_rhp.spawn, g_rhp.own ? "yes" : "NO", (unsigned long long)g_rhp.home,
        c.hpPct ? c.hpPct : 100, toBoss / 100, toBoss % 100,
        live ? (int)g_rush_byBoss : 100, live ? (int)g_rush_pct : 100, live ? N3RushKindName((int)g_rush_kind) : "-", c.basePct ? c.basePct : 100, live ? "live" : "off",
        gChance, gCd, gOk ? "EnemyAI took it" : "not sent / EnemyAI old",
        pc, pm, cd == PH_CANTDIE ? "CAN'T DIE" : cd ? "ON" : "OFF", TrNoDeath(), g_tr_nodeath_now, g_rf.session ? g_tr.tok : g_tr.active ? "Training (not rush)" : "none");
    if (k < 0) k = 0; if (k >= n) k = n - 1;
    return k;
}
