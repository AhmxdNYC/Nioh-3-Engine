// practice_stats_ini.h - [Practice] keys of Nioh3Training.ini: load, save, live re-read (Training).
// Needs g_pst (PstCfg), g_dir, Log, practice_stats.h.
// Tools batch B: the Frame Meter keys (FrameMeter, PlayerFrameMeter, KiWindow, NegKiMeter, the lanes, style, size, place) are the Frame
// Meter's own settings now (Mods\FrameMeter\Nioh3FrameMeter.ini [FrameMeter], moved there once by the meter; frame_meter/fm_settings_calc.h).
// Training still loads its old copies but never uses or writes them: PracticeStatGet / Set forward those ids (training/meter_link.h).
#ifndef N3_PRACTICE_STATS_INI_H
#define N3_PRACTICE_STATS_INI_H
#include "practice_keys.h"       // kPstKey / PstKey / PstSkyKey
#include "practice_ini_sync.h"   // B4: PsyMarkDirty / PsyMerge / PsySave (only keys changed in game are written)
static void PstLoadIni(const char* ini) {
    for (int i = 0; i < PS_N; ++i) g_pst.v[i] = PstSkyKey(i) ? 0 : PstFromIni(i, (int)GetPrivateProfileIntA("Practice", PstKey(i), PstToIni(i, PstDefault(i)), ini));
    Log("PRACTICE stats (#22389): PlayerInfiniteKi %d, DamageDealtPct %d, DamageTakenPct %d, BossKiDrainPerSec %d, BossSpeedPct %d, PlayerInfiniteNinjutsu %d, PlayerSpeedPct %d, FrameMeter %d, KiDamageDealtPct %d, OneHitKiBreak %d, HoldKiBreak %d, TimeOfDayMin %d, Weather %d (%s)",
        g_pst.v[0], g_pst.v[1], g_pst.v[2], g_pst.v[3], g_pst.v[4], g_pst.v[5], g_pst.v[6], g_pst.v[7], g_pst.v[8], g_pst.v[9], g_pst.v[PS_HOLD_KI_BREAK],
        PstTodToIni(g_pst.v[PS_TIME_OF_DAY]), g_pst.v[PS_WEATHER], PstWeatherName(g_pst.v[PS_WEATHER]));
    Log("PRACTICE PlayerInfiniteSoulCore %d (pc #57367)", g_pst.v[PS_PLAYER_INF_SOUL]);
    Log("PRACTICE ArtsProficiencyAlwaysFull %d, ArtsProficiencyNeverEnds %d", g_pst.v[PS_AP_FULL], g_pst.v[PS_AP_HOLD]);
    Log("PRACTICE Ki break (#23013): KiLog %d, HoldKiBreakV2 %d, KiFloorDepth %d %%", g_pst.v[PS_KI_LOG], g_pst.v[PS_HOLD_KI_V2], g_pst.v[PS_KI_FLOOR]);
}
static char g_pst_ini_file[MAX_PATH];  // empty = TrIniPath (Training)
// Training: the same file PstLoadIni read (training_pump.h TrIniPath: Mods\\Training\\ if there, else a not-yet-moved root ini). The save and
// the poll used g_dir alone, so with only the root ini present a save created a second Nioh3Training.ini that the next start ignored.
static void PstIniFile(char ini[MAX_PATH]) { if (g_pst_ini_file[0]) snprintf(ini, MAX_PATH, "%s", g_pst_ini_file); else TrIniPath(ini); }
static volatile LONG g_pst_saving; static ULONGLONG g_pst_iniStamp;  // ini mtime we last wrote / loaded (live reload, user #22826: a hand-edited 0 must switch a setting off at once)
static ULONGLONG PstIniStamp(const char* ini) { WIN32_FILE_ATTRIBUTE_DATA d; if (!GetFileAttributesExA(ini, GetFileExInfoStandard, &d)) return 0; return ((ULONGLONG)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime; }
// B4 (audit M1 / G1 #7): per-key "changed in game, not yet saved". PstSaveThread writes ONLY these keys (it used to rewrite
// all of [Practice] from memory, putting old values back over a Mod Forge edit made less than a second before).
static volatile LONG g_pst_dirty[PS_N];
static volatile LONG g_pst_remerge;  // 1 = the next poll re-reads [Practice] even if the mtime matches (set after our own save)
static void PstMergeLog(const char* key, int from, int to) { Log("PRACTICE stats: ini changed on disk, %s %d -> %d", key, from, to); }
static int PstMergeRead(const char* ini, int i) { return PsyReadKey(ini, i); }
static DWORD WINAPI PstSaveThread(LPVOID p) {
    (void)p; char ini[MAX_PATH]; PstIniFile(ini);
    // Re-read first (a Forge edit not yet polled is taken in, never overwritten), then write only the changed keys.
    const int wrote = PsySave(ini, g_pst.v, g_pst_dirty, PstMergeLog, PstMergeRead);
    g_pst_iniStamp = PstIniStamp(ini);
    InterlockedExchange(&g_pst_remerge, 1);  // an edit landing between our re-read and our write shares this mtime: look once more
    Log("PRACTICE stats: saved %d changed key(s) to [Practice]", wrote);
    InterlockedDecrement(&g_pst_saving); return 0;
}
// Once a second: if Nioh3Training.ini changed on disk (not by our own save), re-read [Practice] into memory. Switching OneHitKiBreak (or any toggle) to 0 by hand
// therefore takes effect in the running game; the hooks read g_pst.v on every hit / tick. Keys changed in game and not yet saved keep the game's value.
static void PstIniPoll(void) {
    static DWORD last; const DWORD now = GetTickCount(); if (now - last < 1000) return; last = now;
    if (g_pst_saving > 0) return;
    char ini[MAX_PATH]; PstIniFile(ini);
    const ULONGLONG st = PstIniStamp(ini); if (!st) return;
    if (!g_pst_iniStamp) { g_pst_iniStamp = st; return; }
    const int again = InterlockedExchange(&g_pst_remerge, 0);
    if (st == g_pst_iniStamp && !again) return;
    g_pst_iniStamp = st;
    PsyMerge(ini, g_pst.v, g_pst_dirty, PstMergeLog, PstMergeRead);
}
#endif
