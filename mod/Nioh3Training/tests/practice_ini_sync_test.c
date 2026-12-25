// B4 save discipline (audit M1 / G1 #7 / LS C2 #3): Training's [Practice] save writes only the keys the player changed
// (mod/practice/practice_ini_sync.h). Offline, a temp ini only.
//   py -m ziglang cc -target x86_64-windows-gnu tests/practice_ini_sync_test.c -o build/practice_ini_sync_test.exe
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
#include "../../practice/practice_stats.h"
#include "../../practice/practice_ini_sync.h"

static int g_logs;
static void CountLog(const char* k, int a, int b) { (void)k; (void)a; (void)b; ++g_logs; }
static int Disk(const char* ini, const char* key) { return (int)GetPrivateProfileIntA("Practice", key, -999, ini); }
static void Put(const char* ini, const char* key, int v) { char s[16]; snprintf(s, sizeof s, "%d", v); WritePrivateProfileStringA("Practice", key, s, ini); }

static int LatchedRead(const char* ini, int i) { return i == PS_FRAME_METER ? 1 : PsyReadKey(ini, i); }

int main(void) {
    char ini[MAX_PATH]; GetTempPathA(MAX_PATH, ini); strcat(ini, "n3_practice_ini_sync_test.ini");
    DeleteFileA(ini);
    PstCfg c; PstDefaults(&c);
    volatile LONG dirty[PS_N]; memset((void*)dirty, 0, sizeof dirty);
    // The shipped-like file: every key at its default.
    for (int i = 0; i < PS_N; ++i) if (!PstSkyKey(i)) Put(ini, PstKey(i), PstToIni(i, c.v[i]));

    // 1. Mod Forge sets FrameMeterX (X) while the game runs; within the same second (before the 1 s poll) the player turns
    //    One-hit Ki break (Y) on in game. The save writes Y only; X keeps Forge's value and the game takes it in.
    Put(ini, "FrameMeterX", 640);
    PsyMarkDirty(dirty, PS_ONE_HIT_KI); c.v[PS_ONE_HIT_KI] = 1;
    g_logs = 0;
    assert(PsySave(ini, c.v, dirty, CountLog, 0) == 1);
    assert(Disk(ini, "FrameMeterX") == 640);           // X preserved
    assert(Disk(ini, "OneHitKiBreak") == 1);           // Y saved
    assert(c.v[PS_FRAME_X] == PstClamp(PS_FRAME_X, 640) && g_logs == 1);  // the running game took X in (re-read before the write)
    for (int i = 0; i < PS_N; ++i) assert(!dirty[i]);  // flags cleared

    // 2. A second save with nothing new changed writes nothing, even after another Forge edit.
    Put(ini, "BossSpeedPct", 150);
    assert(PsySave(ini, c.v, dirty, 0, 0) == 0);
    assert(Disk(ini, "BossSpeedPct") == 150 && c.v[PS_BOSS_SPEED] == PstClamp(PS_BOSS_SPEED, 150));

    // 3. The poll merge keeps an unsaved in-game change: the player set DamageDealtPct 200, Forge wrote 50 to it meanwhile.
    PsyMarkDirty(dirty, PS_DMG_DEALT); c.v[PS_DMG_DEALT] = 200;
    Put(ini, "DamageDealtPct", 50);
    Put(ini, "KiLog", 1);
    PsyMerge(ini, c.v, dirty, 0, 0);
    assert(c.v[PS_DMG_DEALT] == 200 && c.v[PS_KI_LOG] == 1);
    assert(PsySave(ini, c.v, dirty, 0, 0) == 1 && Disk(ini, "DamageDealtPct") == 200);  // the player's own change wins its key

    // 4. Weather / time of day are never touched here (they live in Nioh3Weather.ini).
    PsyMarkDirty(dirty, PS_WEATHER); PsyMarkDirty(dirty, PS_TIME_OF_DAY);
    assert(!dirty[PS_WEATHER] && !dirty[PS_TIME_OF_DAY]);
    assert(PsySave(ini, c.v, dirty, 0, 0) == 0 && Disk(ini, "Weather") == -999 && Disk(ini, "TimeOfDayMin") == -999);

    // 4b. The two numbers without a setting: whatever an old file says there, nothing is read or written.
    Put(ini, "SoulCoreDamagePct", 300); PsyMarkDirty(dirty, PS_FREE_36); PsyMarkDirty(dirty, PS_FREE_37);
    assert(!dirty[PS_FREE_36] && !dirty[PS_FREE_37] && !PsyMerge(ini, c.v, dirty, 0, 0) && !c.v[PS_FREE_36] && PsySave(ini, c.v, dirty, 0, 0) == 0 && Disk(ini, "SoulCoreDamagePct") == 300);

    // 5. The key table matches the PS_* ids (append-only ABI).
    assert(!strcmp(PstKey(PS_FRAME_X), "FrameMeterX") && !strcmp(PstKey(PS_ONE_HIT_KI), "OneHitKiBreak") && !strcmp(PstKey(PS_BOSS_NUMBERS), "BossNumbers"));

    // 6. The merge reader hook: the frame meter master is latched for the session ([Mods] FrameMeter), a [Practice] FrameMeter=0
    //    on disk must not switch it off; other keys still come from disk.
    c.v[PS_FRAME_METER] = 1; Put(ini, "FrameMeter", 0); Put(ini, "FrameMeterY", 300);
    PsyMerge(ini, c.v, dirty, 0, LatchedRead);
    assert(c.v[PS_FRAME_METER] == 1 && c.v[PS_FRAME_Y] == PstClamp(PS_FRAME_Y, 300));

    DeleteFileA(ini);
    printf("practice_ini_sync_test: PASS (only player-changed [Practice] keys are written; Forge edits kept and taken in)\n");
    return 0;
}
