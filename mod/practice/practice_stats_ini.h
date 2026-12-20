// practice_stats_ini.h - [Practice] keys of Nioh3Training.ini: names, load, save, live re-read. Moved out of practice_stats_game.h
// unchanged so the standalone meter host (mod/meterhost/meterhost.c, no Training loaded) reads the frame meter settings with the same code.
// Needs g_pst (PstCfg), g_dir, Log, practice_stats.h and shared/meter_onoff.h.
#ifndef N3_PRACTICE_STATS_INI_H
#define N3_PRACTICE_STATS_INI_H
// [Practice] ini key per setting (index = PS_*). Rewrite M7: was an if/ternary chain; same names (generated from it).
static const char* const kPstKey[PS_N] = {
    "PlayerInfiniteKi",  // PS_PLAYER_INF_KI
    "DamageDealtPct",  // PS_DMG_DEALT
    "DamageTakenPct",  // PS_DMG_TAKEN
    "BossKiDrainPerSec",  // PS_BOSS_KI_DRAIN
    "BossSpeedPct",  // PS_BOSS_SPEED
    "PlayerInfiniteNinjutsu",  // PS_PLAYER_INF_NIN
    "PlayerSpeedPct",  // PS_PLAYER_SPEED
    "FrameMeter",  // PS_FRAME_METER
    "KiDamageDealtPct",  // PS_KI_DEALT
    "OneHitKiBreak",  // PS_ONE_HIT_KI
    "PlayerFrameMeter",  // PS_PLAYER_METER
    "HoldKiBreak",  // PS_HOLD_KI_BREAK
    "TimeOfDayMin",  // PS_TIME_OF_DAY
    "Weather",  // PS_WEATHER
    "KiLog",  // PS_KI_LOG
    "HoldKiBreakV2",  // PS_HOLD_KI_V2
    "KiFloorDepth",  // PS_KI_FLOOR
    "NegKiMeter",  // PS_NEG_KI_METER
    "FrameMeterLegend",  // PS_FRAME_LEGEND
    "FrameMeterReadout",  // PS_FRAME_READOUT
    "FrameMeterKi",  // PS_FRAME_KI
    "KiWindow",  // PS_KI_WINDOW
    "FrameMeterIFrames",  // PS_FRAME_IFR
    "FrameMeterPlayerRow",  // PS_FRAME_PROW
    "FrameMeterKeyStartup",  // PS_KEY_STARTUP
    "FrameMeterKeyActive",  // PS_KEY_ACTIVE
    "FrameMeterKeyRecovery",  // PS_KEY_RECOVERY
    "FrameMeterKeyUnblockable",  // PS_KEY_UNBLOCK
    "FrameMeterKeyGrab",  // PS_KEY_GRAB
    "FrameMeterKeyOther",  // PS_KEY_OTHER
    "FrameMeterKeyTiming",  // PS_KEY_TIMING
    "FrameMeterKeyKi",  // PS_KEY_KI
    "FrameMeterKeyIFrames",  // PS_KEY_IFR
    "FrameMeterStyle",  // PS_FRAME_STYLE
    "FrameMeterRingSize",  // PS_FRAME_SIZE
    "PlayerInfiniteSoulCore",  // PS_PLAYER_INF_SOUL
    "SoulCoreDamagePct",  // PS_SOUL_DMG
    "SoulCoreTransformDamagePct",  // PS_SOUL_DMG_TF
    "FrameMeterScale",  // PS_FRAME_SCALE
    "FrameMeterX",  // PS_FRAME_X
    "FrameMeterY",  // PS_FRAME_Y
    "DarkRealm",  // PS_DARK_REALM (human #156969/#156988)
    "BossNumbers",  // PS_BOSS_NUMBERS (human 2026-12-03)
};
static const char* PstKey(int what) { return kPstKey[what]; }
// TimeOfDayMin / Weather belong to Nioh3Weather.ini (#204526): Training never reads, writes or reloads them from [Practice]
static inline int PstSkyKey(int what) { return what == PS_TIME_OF_DAY || what == PS_WEATHER; }
// human 2026-12-19: the frame meter has no inner on/off: the FrameMeter DLL loaded = on ([Mods] FrameMeter, Mods page / Mod Forge, is the
// switch). PS_FRAME_METER is the latched session value (shared/meter_onoff.h); the first run migrates: every display part off before
// (FrameMeter, PlayerFrameMeter, KiWindow all 0) -> [Mods] FrameMeter=0 for the next start. Nioh3Training_PracticeStatSet(PS_FRAME_METER)
// is the live Mods-page toggle (Nioh3FrameMeter_SetOn forwards to it while Training is loaded).
static int g_pst_fm_sess = -1;
static int PstFrameMeterOn(const char* ini) {
    const int old = g_pst.v[PS_FRAME_METER] || g_pst.v[PS_PLAYER_METER] || g_pst.v[PS_KI_WINDOW];
    return N3MeterOnLoad(&g_pst_fm_sess, ini, "Practice", PstKey(PS_FRAME_METER), old, "FrameMeterOnFromModsV", "FrameMeter");
}
static void PstLoadIni(const char* ini) {
    for (int i = 0; i < PS_N; ++i) g_pst.v[i] = PstSkyKey(i) ? 0 : PstFromIni(i, (int)GetPrivateProfileIntA("Practice", PstKey(i), PstToIni(i, PstDefault(i)), ini));
    g_pst.v[PS_FRAME_METER] = PstFrameMeterOn(ini);
    Log("PRACTICE stats (#22389): PlayerInfiniteKi %d, DamageDealtPct %d, DamageTakenPct %d, BossKiDrainPerSec %d, BossSpeedPct %d, PlayerInfiniteNinjutsu %d, PlayerSpeedPct %d, FrameMeter %d, KiDamageDealtPct %d, OneHitKiBreak %d, HoldKiBreak %d, TimeOfDayMin %d, Weather %d (%s)",
        g_pst.v[0], g_pst.v[1], g_pst.v[2], g_pst.v[3], g_pst.v[4], g_pst.v[5], g_pst.v[6], g_pst.v[7], g_pst.v[8], g_pst.v[9], g_pst.v[PS_HOLD_KI_BREAK],
        PstTodToIni(g_pst.v[PS_TIME_OF_DAY]), g_pst.v[PS_WEATHER], PstWeatherName(g_pst.v[PS_WEATHER]));
    Log("PRACTICE PlayerInfiniteSoulCore %d (pc #57367)", g_pst.v[PS_PLAYER_INF_SOUL]);
    Log("PRACTICE Ki break (#23013): KiLog %d, HoldKiBreakV2 %d, KiFloorDepth %d %%", g_pst.v[PS_KI_LOG], g_pst.v[PS_HOLD_KI_V2], g_pst.v[PS_KI_FLOOR]);
}
static char g_pst_ini_file[MAX_PATH];  // set by the standalone meter host (its g_dir is the game folder); empty = g_dir (Training)
static void PstIniFile(char ini[MAX_PATH]) { if (g_pst_ini_file[0]) snprintf(ini, MAX_PATH, "%s", g_pst_ini_file); else snprintf(ini, MAX_PATH, "%s\\Nioh3Training.ini", g_dir); }
static volatile LONG g_pst_saving; static ULONGLONG g_pst_iniStamp;  // ini mtime we last wrote / loaded (live reload, user #22826: a hand-edited 0 must switch a setting off at once)
static ULONGLONG PstIniStamp(const char* ini) { WIN32_FILE_ATTRIBUTE_DATA d; if (!GetFileAttributesExA(ini, GetFileExInfoStandard, &d)) return 0; return ((ULONGLONG)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime; }
static DWORD WINAPI PstSaveThread(LPVOID p) {
    (void)p; char ini[MAX_PATH], v[16]; PstIniFile(ini);
    for (int i = 0; i < PS_N; ++i) { if (PstSkyKey(i)) continue; snprintf(v, sizeof v, "%d", PstToIni(i, g_pst.v[i])); WritePrivateProfileStringA("Practice", PstKey(i), v, ini); }
    WritePrivateProfileStringA(0, 0, 0, ini); g_pst_iniStamp = PstIniStamp(ini); InterlockedDecrement(&g_pst_saving); return 0;
}
// Once a second: if Nioh3Training.ini changed on disk (not by our own save), re-read [Practice] into memory. Switching OneHitKiBreak (or any toggle) to 0 by hand
// therefore takes effect in the running game; the hooks read g_pst.v on every hit / tick.
static void PstIniPoll(void) {
    static DWORD last; const DWORD now = GetTickCount(); if (now - last < 1000) return; last = now;
    if (g_pst_saving > 0) return;
    char ini[MAX_PATH]; PstIniFile(ini);
    const ULONGLONG st = PstIniStamp(ini); if (!st) return;
    if (!g_pst_iniStamp) { g_pst_iniStamp = st; return; }
    if (st == g_pst_iniStamp) return;
    g_pst_iniStamp = st;
    for (int i = 0; i < PS_N; ++i) { if (PstSkyKey(i)) continue; const int nv = i == PS_FRAME_METER ? PstFrameMeterOn(ini) : PstClamp(i, PstFromIni(i, (int)GetPrivateProfileIntA("Practice", PstKey(i), PstToIni(i, PstDefault(i)), ini))); if (nv != g_pst.v[i]) { Log("PRACTICE stats: ini changed on disk, %s %d -> %d", PstKey(i), g_pst.v[i], nv); g_pst.v[i] = nv; } }
}
#endif
