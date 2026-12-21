// ai_master.h - ONE switch for the whole AI overhaul (user 2026-12-07 22:00): [AiMaster] Enable (default 1).
// The switch is the one checkbox on the F10 "Enemy AI" tab (mod/enemyai/manifest.ini: the tab writes [AiMaster] Enable in Nioh3Training.ini).
// Training watches that ini and applies a change within a second (AiMasterWatch, called from the game-thread pump), so the checkbox is live.
// ON  = every feature runs exactly as the per-feature ini keys say (the game ini enables the signed-off set).
// OFF = everything the overhaul adds is off, spawns included (field adds, elite bosses, base bosses + reinforcements, base hold), so the game
//       plays stock. Implementation: the per-feature enable switches are snapshotted when the master goes OFF and restored when it goes ON again.
//       Covered: group turns (+ per-type aggression), reactions / punishes, squad rules, combo pressure (+ tempo and repetition escalation, which
//       ride on it), deflect (+ perfect evade, which rides on it), flanking, every spawn rule, Ki regen, ReadPunish, MageProd, second wind.
// Console / CE test scripts can still write single feature switches while the master is ON; while OFF the master wins at the moment it is flipped.
// A game build the AI was never checked on locks the master OFF (training_pump.h WkAiOverhaulIni): the checkbox cannot turn it back on.
#pragma once
static int g_am_on = 1;        // [AiMaster] Enable
static int g_am_state = 1;     // what is applied right now: 1 features as configured, 0 forced off
static int g_am_ready;         // the worker has loaded every feature's ini (the watcher only acts after that)
static int g_am_lock;          // unknown game build: forced off for the session
static struct { int ga, rx, sq, pr, da, fk, elc, elp, bx, kr, rpn, sw, mg; } g_am_s;   // snapshot while OFF

// v3.00.01 port: adds / elite camps / base hold spawn through CreateDynamic 1C0C5E0, which is not translated yet -> they stay off on a ported build until it is
static int PortSpawnOk(void) { return !g_gr_port || (GrPortLookup(0x1C0C5E0) && GrPortLookup(0x3F9E58)); }
// base hold also needs the three area-conquest hooks (2BE394 / 30A760 / 1C24E54); only ported ones count
static int PortBaseOk(void) { return PortSpawnOk() && (!g_gr_port || (GrPortLookup(0x2BE394) && GrPortLookup(0x30A760) && GrPortLookup(0x1C24E54))); }
static void AiMasterSnap(void) {
    g_am_s.ga = g_ga_enable; g_am_s.rx = g_rx_enable; g_am_s.sq = g_sq_enable; g_am_s.pr = g_pr_on; g_am_s.da = g_da_on; g_am_s.fk = g_fk_on;
    g_am_s.elc = g_el_camps; g_am_s.elp = g_el_pockets; g_am_s.bx = g_bx_on; g_am_s.kr = g_kr_enable;
    g_am_s.rpn = g_rpn_on; g_am_s.sw = g_sw_on; g_am_s.mg = g_mg_on;
}
static void AiMasterApply(int on) {
    on = on != 0;
    if (on == g_am_state) { g_am_on = on; return; }
    if (!on) {
        AiMasterSnap();
        g_ga_enable = 0; g_rx_enable = 0; g_sq_enable = 0; g_pr_on = 0; g_da_on = 0; g_fk_on = 0;
        g_el_camps = 0; g_el_pockets = 0; g_bx_on = 0; g_kr_enable = 0; g_rpn_on = 0; g_sw_on = 0; g_mg_on = 0;
    } else {
        g_ga_enable = g_am_s.ga; g_rx_enable = g_am_s.rx; g_sq_enable = g_am_s.sq; g_pr_on = g_am_s.pr; g_da_on = g_am_s.da; g_fk_on = g_am_s.fk;
        { const int sp = PortSpawnOk(); g_el_camps = g_am_s.elc && sp; g_el_pockets = g_am_s.elp && sp; g_bx_on = g_am_s.bx && PortBaseOk(); }
        g_kr_enable = g_am_s.kr; g_rpn_on = g_am_s.rpn; g_sw_on = g_am_s.sw; g_mg_on = g_am_s.mg;
        if (g_ga_enable) GaInstall();
    }
    g_am_state = on; g_am_on = on;
    Log("AIMASTER: %s (group turns %d, punishes %d, squad %d, pressure %d, deflect %d, flank %d, elite camps %d, elite pockets %d, base hold %d, ki regen %d, readpunish %d, second wind %d, mageprod %d)",
        on ? "ON - features as configured" : "OFF - stock behaviour, no spawns",
        g_ga_enable, g_rx_enable, g_sq_enable, g_pr_on, g_da_on, g_fk_on, g_el_camps, g_el_pockets, g_bx_on, g_kr_enable, g_rpn_on, g_sw_on, g_mg_on);
}
static void AiMasterLoadIni(const char* ini) {   // call after every feature's own LoadIni
    const int want = GetPrivateProfileIntA("AiMaster", "Enable", 1, ini) != 0;
    g_am_state = 1; g_am_on = 1;
    Log("AIMASTER ini: Enable %d (one switch for all AI features, F10 Enemy AI tab, applied live)", want);
    if (!want) AiMasterApply(0);
    else if (!PortSpawnOk()) { g_el_camps = 0; g_el_pockets = 0; g_bx_on = 0; Log("AIMASTER: ported build - CreateDynamic is not translated, elite / add spawns and base hold forced off (everything else as configured)"); }
    else if (!PortBaseOk()) { g_bx_on = 0; Log("AIMASTER: ported build - spawns ON (CreateDynamic translated); base hold forced off: its area-conquest hooks are not translated yet"); }
    g_am_ready = 1;
}
static void AiMasterLock(void) { AiMasterApply(0); g_am_lock = 1; }   // unknown game build
// Game-thread pump: every 500 ms, if Nioh3Training.ini changed on disk (the F10 Enemy AI tab saves it), apply [AiMaster] Enable.
static void AiMasterWatch(void) {
    static ULONGLONG last; static FILETIME seen; static int have;
    if (!g_am_ready || g_am_lock) return;
    const ULONGLONG now = GetTickCount64(); if (now - last < 500) return; last = now;
    char ini[MAX_PATH]; TrIniPath(ini); WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExA(ini, GetFileExInfoStandard, &fa)) return;
    if (have && CompareFileTime(&fa.ftLastWriteTime, &seen) == 0) return;
    const int first = !have; seen = fa.ftLastWriteTime; have = 1; if (first) return;
    const int want = GetPrivateProfileIntA("AiMaster", "Enable", 1, ini) != 0;
    if (want != g_am_state) { Log("AIMASTER: [AiMaster] Enable changed to %d in the ini (F10 Enemy AI tab) -> applying now", want); AiMasterApply(want); }
}
// ABI (console / CE scripts): Get = 1 / 0; Set value -1 flips; persist 1 writes [AiMaster] Enable. Returns the new state.
N3T_API int Nioh3Training_AiMasterGet(void) { return g_am_state; }
N3T_API int Nioh3Training_AiMasterSet(int value, int persist) {
    if (g_am_lock) return 0;
    if (value == -1) value = !g_am_state;
    AiMasterApply(value != 0);
    if (persist) {
        char ini[MAX_PATH]; TrIniPath(ini);
        if (!WritePrivateProfileStringA("AiMaster", "Enable", g_am_state ? "1" : "0", ini)) Log("AIMASTER: saving Enable FAILED (error %lu)", GetLastError());
    }
    return g_am_state;
}
