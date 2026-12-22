// ai_master.h - ONE switch for the whole AI overhaul: [AiMaster] Enable in Nioh3EnemyAI.ini (the "Enemy AI overhaul" row of the Enemy AI tab).
// The tick watches the ini and applies a change within a second; the mod's own switch ([Mods] EnemyAI) counts as off too, and so
// does a missing Combat or Bosses tool (ai_host.h AiKnowsBosses).
// ON  = every feature runs as its own ini keys say.
// OFF = everything the overhaul adds is off, spawns included, so the game plays stock. The features' switches are kept while it is off and put back
//       when it goes on again: group turns (+ aggression), reactions / punishes, squad rules, combo pressure (+ tempo and repetition escalation), deflect
//       (+ perfect evade), flanking, every spawn rule, Ki regen, ReadPunish, second wind, MageProd. The hooks stay in and pass through.
// The [BossAI] knobs (boss_ai_cd.h) are not part of it.
#pragma once
static int g_am_state = 1;     // what is applied right now: 1 features as configured, 0 off
static int g_am_want = 1;      // [AiMaster] Enable as last read
static int g_am_ready;         // every feature's ini is loaded
static struct { int ga, rx, sq, pr, da, fk, elc, elp, bx, kr, rpn, sw, mg; } g_am_s;   // the switches while OFF
static void AiMasterApply(int on) {
    if (on == g_am_state) return;
    if (!on) {
        g_am_s.ga = g_ga_enable; g_am_s.rx = g_rx_enable; g_am_s.sq = g_sq_enable; g_am_s.pr = g_pr_on; g_am_s.da = g_da_on; g_am_s.fk = g_fk_on;
        g_am_s.elc = g_el_camps; g_am_s.elp = g_el_pockets; g_am_s.bx = g_bx_on; g_am_s.kr = g_kr_enable; g_am_s.rpn = g_rpn_on; g_am_s.sw = g_sw_on; g_am_s.mg = g_mg_on;
        g_ga_enable = 0; g_rx_enable = 0; g_sq_enable = 0; g_pr_on = 0; g_da_on = 0; g_fk_on = 0;
        g_el_camps = 0; g_el_pockets = 0; g_bx_on = 0; g_kr_enable = 0; g_rpn_on = 0; g_sw_on = 0; g_mg_on = 0;
    } else {
        g_ga_enable = g_am_s.ga; g_rx_enable = g_am_s.rx; g_sq_enable = g_am_s.sq; g_pr_on = g_am_s.pr; g_da_on = g_am_s.da; g_fk_on = g_am_s.fk;
        g_el_camps = g_am_s.elc; g_el_pockets = g_am_s.elp; g_bx_on = g_am_s.bx; g_kr_enable = g_am_s.kr; g_rpn_on = g_am_s.rpn; g_sw_on = g_am_s.sw; g_mg_on = g_am_s.mg;
        if (g_ga_enable) GaInstall();
    }
    g_am_state = on;
    Log("AI overhaul %s (group turns %d, punishes %d, squad %d, pressure %d, deflect %d, flank %d, spawns %d, pockets %d, base hold %d, ki regen %d, readpunish %d, second wind %d, mageprod %d)",
        on ? "ON: features as configured" : "OFF: stock behaviour, no spawns",
        g_ga_enable, g_rx_enable, g_sq_enable, g_pr_on, g_da_on, g_fk_on, g_el_camps, g_el_pockets, g_bx_on, g_kr_enable, g_rpn_on, g_sw_on, g_mg_on);
}
static int AiMasterRead(const char* ini) { return GetPrivateProfileIntA("AiMaster", "Enable", 0, ini) != 0; }
static void AiMasterWatch(void) {   // from the tick, every 500 ms: the ini only when it changed on disk
    static ULONGLONG last; static FILETIME seen; const ULONGLONG now = GetTickCount64();
    if (!g_am_ready || now - last < 500) return; last = now;
    char ini[MAX_PATH]; AiPath(ini, sizeof ini, "Nioh3EnemyAI.ini"); WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExA(ini, GetFileExInfoStandard, &fa) && CompareFileTime(&fa.ftLastWriteTime, &seen)) { seen = fa.ftLastWriteTime; g_am_want = AiMasterRead(ini);
        const int ps = GetPrivateProfileIntA("Spawns", "PersistSpawns", 0, ini) != 0; if (ps != g_ps_on) { g_ps_on = ps; Log("PERSIST spawns during the session: %s (%d group(s) remembered)", ps ? "ON" : "off", g_ps_n); } }   // the second box of the tab, live too
    AiMasterApply(g_am_want && lg_on() && AiKnowsBosses());
}
