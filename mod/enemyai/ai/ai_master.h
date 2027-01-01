// ai_master.h - ONE switch for the whole AI overhaul: [AiMaster] Enable in Nioh3EnemyAI.ini (the "Enemy AI overhaul" row of the Enemy AI tab).
// A thread watches the ini and the tick applies a change within a second; the mod's own switch ([Mods] EnemyAI) counts as off too, and so
// does a missing Combat or Bosses tool (ai_host.h AiKnowsBosses).
// ON  = every feature runs as its own ini keys say.
// OFF = everything the overhaul adds is off, spawns included, so the game plays stock. The features' switches are kept while it is off and put back
//       when it goes on again: group turns (+ aggression), reactions / punishes, squad rules, combo pressure (+ tempo and repetition escalation), deflect
//       (+ perfect evade), flanking, every spawn rule, Ki regen, ReadPunish, second wind, MageProd. The hooks stay in and pass through.
// A Roguelike run switches it on (or off) for its own enemies, whatever [AiMaster] says, and gives its own numbers (ai_host.h g_ai_mind, AiNumbers).
// It also goes off while a boss with a difficulty of its own is up (ai_host.h AiOwners). The [BossAI] knobs (boss_ai_cd.h) are not part of it.
#pragma once
#include "choices.h"
static int g_am_state = 1;     // what is applied right now: 1 features as configured, 0 off
static int g_am_want = 1;      // [AiMaster] Enable as last read
static int g_am_ready;         // every feature's ini is loaded
static struct { int ga, rx, sq, pr, da, fk, elc, elp, bx, kr, rpn, sw, mg; } g_am_s;   // the switches while OFF
static void AiMasterApply(int on) {
    if (on == g_am_state) return;
    if (!on) {
        g_am_s.ga = g_ga_enable; g_am_s.rx = g_rx_enable; g_am_s.sq = g_sq_enable; g_am_s.pr = g_pr_on; g_am_s.da = g_da_on; g_am_s.fk = g_st_on;
        g_am_s.elc = g_el_camps; g_am_s.elp = g_el_pockets; g_am_s.bx = g_bx_on; g_am_s.kr = g_kr_enable; g_am_s.rpn = g_rpn_on; g_am_s.sw = g_sw_on; g_am_s.mg = g_mg_on;
        g_ga_enable = 0; g_rx_enable = 0; g_sq_enable = 0; g_pr_on = 0; g_da_on = 0; g_st_on = 0;
        g_el_camps = 0; g_el_pockets = 0; g_bx_on = 0; g_kr_enable = 0; g_rpn_on = 0; g_sw_on = 0; g_mg_on = 0;
    } else {
        g_ga_enable = g_am_s.ga; g_rx_enable = g_am_s.rx; g_sq_enable = g_am_s.sq; g_pr_on = g_am_s.pr; g_da_on = g_am_s.da; g_st_on = g_am_s.fk;
        g_el_camps = g_am_s.elc; g_el_pockets = g_am_s.elp; g_bx_on = g_am_s.bx; g_kr_enable = g_am_s.kr; g_rpn_on = g_am_s.rpn; g_sw_on = g_am_s.sw; g_mg_on = g_am_s.mg;
        if (g_ga_enable) GaInstall(); StInstall();
    }
    InterlockedIncrement(&g_ga_cy_era); g_am_state = on;
    Log("AI overhaul %s (group turns %d, punishes %d, squad %d, pressure %d, deflect %d, flank %d, spawns %d, pockets %d, base hold %d, ki regen %d, readpunish %d, second wind %d, mageprod %d)",
        on ? "ON: features as configured" : "OFF: stock behaviour, no spawns",
        g_ga_enable, g_rx_enable, g_sq_enable, g_pr_on, g_da_on, g_st_on, g_el_camps, g_el_pockets, g_bx_on, g_kr_enable, g_rpn_on, g_sw_on, g_mg_on);
}
static int AiMasterRead(const char* ini) { return GetPrivateProfileIntA("AiMaster", "Enable", 1, ini) != 0; }
// The other rows of the page, live too. A row that did not change touches nothing, so a feature a fault turned off stays off.
static AiChoice g_ch = {AI_NORMAL, 1, 1, 1}, g_ch_new; static AiNums g_ch_base;
static AiChoice AiChoiceRead(const char* ini) {
    const AiChoice c = {AiPick((int)GetPrivateProfileIntA("AiMaster", "Strength", AI_NORMAL, ini), AI_LIGHT, AI_HARD), GetPrivateProfileIntA("Spawns", "ExtraEnemies", 1, ini) != 0,
        GetPrivateProfileIntA("Spawns", "Ambushes", 1, ini) != 0, GetPrivateProfileIntA("SecondWind", "Enable", 1, ini) != 0}; return c; }
static int AiWanted(void) { return AiWant(g_am_want, g_ai_asked, g_ai_mind.on); }   // the run's wish while one is on, else [AiMaster] Enable
static void AiNumbers(void) {   // attackers and attack rate: the run's while it asks for smarter enemies, else Strength
    const AiNums n = g_ai_asked && g_ai_mind.on ? AiRunNums(g_ch_base, g_ai_mind.attackers, g_ai_mind.attackersBig, g_ai_mind.ratePct) : AiStrength(g_ch_base, g_ch.strength);
    if (g_ga_sl.cap == n.cap && g_ga_sl.bigCap == n.bigCap && g_ga_all == n.all) return;
    g_ga_sl.cap = n.cap; g_ga_sl.bigCap = n.bigCap; g_ga_all = n.all; Log("AI overhaul: %d attackers at once, %d in a big fight, attack rate %d %%", n.cap, n.bigCap, n.all); }
// what the run's page is told: is the overhaul there, and does it play the enemies now. From the thread below, so a load does not end it
static void AiSayMind(void) { const N3RunMindApi* q = AiMinds(); if (q) q->here(AI_TAG, !lg_on() || !g_am_ready || g_on.on ? N3RM_NONE : g_ai_asked && g_am_state && g_ga_enable && g_ga_hooked == 1 ? N3RM_RUNS : N3RM_READY); }
static void AiChoose(AiChoice c, int first) {
    if (first) { g_ch_base.cap = g_ga_sl.cap; g_ch_base.bigCap = g_ga_sl.bigCap; g_ch_base.all = g_ga_all; }
    if (!first && !memcmp(&c, &g_ch, sizeof c)) return;
    if (first || c.extras != g_ch.extras) g_el_extras = c.extras;
    if (!first && c.ambushes != g_ch.ambushes) g_ab_on = c.ambushes;
    if (!first && c.second != g_ch.second) { if (g_am_state) g_sw_on = c.second; else g_am_s.sw = c.second; }
    g_ch = c; AiNumbers(); Log("AI overhaul: strength %s (%d attackers, %d in a big fight, attack rate %d %%), extra enemies %d, ambushes %d, second wind %d",
        c.strength == AI_LIGHT ? "light" : c.strength == AI_HARD ? "hard" : "normal", g_ga_sl.cap, g_ga_sl.bigCap, g_ga_all, c.extras, c.ambushes, c.second); }
// The settings that work live. A thread of its own looks at the ini twice a second and reads it when it changed (our own writer changes it after every new group: twelve reads of the file, 1-2 ms, did not
// belong into a frame); the tick takes over what it read.
static char g_mw_sec[32768]; static int g_mw_on, g_mw_one; static volatile LONG g_mw_ready, g_mw_run;
static DWORD WINAPI AiMasterThread(LPVOID p) {
    (void)p; char ini[MAX_PATH]; AiPath(ini, sizeof ini, "Nioh3EnemyAI.ini"); FILETIME seen = {0, 0}, cand = {0, 0};
    for (;; Sleep(500)) { AiSayMind(); WIN32_FILE_ATTRIBUTE_DATA fa; memset(&fa, 0, sizeof fa); if (g_mw_ready || g_sd_wrun || !GetFileAttributesExA(ini, GetFileExInfoStandard, &fa)) continue;   // the last one is not taken yet, or our own values are still being written
        // read only once the file has stood still for half a second: a read in the middle of a write once switched the codes and the overhaul off for a moment (2026-12-23 12:47:40)
        if (CompareFileTime(&fa.ftLastWriteTime, &seen) && !CompareFileTime(&fa.ftLastWriteTime, &cand)) { g_mw_on = AiMasterRead(ini); g_ch_new = AiChoiceRead(ini); g_mw_one = GetPrivateProfileIntA("SecondWind", "AlwaysOne", 0, ini) != 0; memset(g_mw_sec, 0, 2); GetPrivateProfileSectionA("Spawns", g_mw_sec, sizeof g_mw_sec, ini);
            if (!g_sd_wrun && g_mw_sec[0]) { seen = fa.ftLastWriteTime; MemoryBarrier(); InterlockedExchange(&g_mw_ready, 1); } }
        cand = fa.ftLastWriteTime; }
}
static volatile LONG g_rm_on;   // red_moves.h
static int g_fm_on;             // field_map.h
static int g_eg_on; // empty_ground.h
static int g_bc_on; // boss_curse.h
static int g_ar_pct; static int ArClamp(int v);   // archer.h
static void AiMasterWatch(void) {   // from the tick
    if (!g_am_ready) return; if (!g_mw_run && !InterlockedExchange(&g_mw_run, 1)) { HANDLE t = CreateThread(0, 0, AiMasterThread, 0, 0, 0); if (t) CloseHandle(t); }
    static ULONGLONG last; const ULONGLONG now = GetTickCount64(); const int news = g_mw_ready && !g_sd_wrun; if (!news && now - last < 250) return; last = now;
    AiOwners(); AiNumbers();
    if (news) { g_am_want = g_mw_on; AiChoose(g_ch_new, 0); const int ps = IsInt(g_mw_sec, "PersistSpawns", 0) != 0; if (ps != g_ps_on) { g_ps_on = ps; Log("PERSIST spawns during the session: %s (%d group(s) remembered)", ps ? "ON" : "off", g_ps_n); }   // the second box of the tab, live too
        if (g_mw_one != g_sw_one) { g_sw_one = g_mw_one; Log("SECONDWIND always one per group: %s", g_sw_one ? "ON" : "off"); }
        const int rm = IsInt(g_mw_sec, "NewRedAttacks", 1) != 0; if (rm != g_rm_on) { g_rm_on = rm; Log("RED ATTACKS %s", rm ? "on" : "off"); }
        const int bs = IsInt(g_mw_sec, "BossSwaps", 1) != 0, fr = IsInt(g_mw_sec, "FieldBossesReturn", 1) != 0; if (bs != g_bs_on || fr != g_fr_want) { g_bs_on = bs; g_fr_want = fr; Log("BOSS SWAP %s, FIELD BOSSES return %s (from the next rest on)", bs ? "on" : "off", fr ? "on" : "off"); }   // two rows of the tab
        const int fb = IsInt(g_mw_sec, "NewFieldBosses", 1) != 0, mb = IsInt(g_mw_sec, "NewMissionBosses", 1) != 0, fm = IsInt(g_mw_sec, "BossMarkers", 0) != 0; if (fb != g_fb_on || mb != g_mb_on || fm != g_fm_on) { g_fb_on = fb; g_mb_on = mb; g_fm_on = fm; Log("FIELD BOSS: new ones %s, MISSION BOSS: new ones %s, BOSS MARKERS %s", fb ? "on" : "off", mb ? "on" : "off", fm ? "on" : "off"); }
        const int eg = IsInt(g_mw_sec, "EmptyGround", 1) != 0; if (eg != g_eg_on) { g_eg_on = eg; Log("EMPTY GROUND %s", eg ? "on" : "off"); }
        const int bc = IsInt(g_mw_sec, "BossCurse", 1) != 0; if (bc != g_bc_on) { g_bc_on = bc; Log("BOSS CURSE %s (from their next coming on)", bc ? "on" : "off"); }
        const int ar = ArClamp(IsInt(g_mw_sec, "ArcherRate", 150)); if (ar != g_ar_pct) { g_ar_pct = ar; Log("ARCHERS: %d %% of the game's rate", ar); }
        SdReadIni(g_mw_sec); InterlockedExchange(&g_mw_ready, 0); }
    AiMasterApply(AiMayRun(AiWanted(), lg_on(), AiKnowsBosses(), g_on.on, g_ai_tier));   // online.h: never while somebody else is in the session
}
