// Nioh3BossInsert.dll (TASK #195783).
// Bodies from boss_insert_game.h and the four probes. The common loader loads this before Training.
// Training resolves the table. It does not link us. No Nioh3Mod_Init: the loader smoke stub supplies that.
#define N3_BOSSINSERT_DLL
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "../training/bi_api.h"
#include "../common/gamerva.h"
#include "../shared/hookchain.h"
#include "../common/mod_base.h"

static BiHost g_host;
static BossInsertApi g_bi_api;
static void (*const BiFileLog)(const char*, ...) = Log;

#undef Log
#define Log(...) do { if (g_host.Log) g_host.Log(__VA_ARGS__); } while (0)

#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../shared/pattern_skip.h"

#define ResEntry g_host.ResEntry
#define PickOwnerEx g_host.PickOwnerEx
#define CreateBoss g_host.CreateBoss
#define PoolAdd g_host.PoolAdd
#define MainCellId g_host.MainCellId
#define CellStarOf g_host.CellStarOf
#define AreaObjPending g_host.AreaObjPending
#define AreaObjDetail g_host.AreaObjDetail
#define ActorDeadNow g_host.ActorDeadNow
#define AsArenaWall g_host.AsArenaWall
#define KbCollect g_host.KbCollect
#define g_owner_resv (*g_host.owner_resv)
#define g_cfg_bi_two (*g_host.cfg_two)
#define KB_MAX 4

#include "../training/boss_insert/boss_insert_game.h"

__declspec(dllexport) BossInsertApi* Nioh3BossInsert_GetApi(void) { return &g_bi_api; }

__declspec(dllexport) void Nioh3BossInsert_Attach(const BiHost* h) {
    if (!h) return;
    g_host = *h;
    g_bi_api.Tick = BossInsertTick;
    g_bi_api.LoadIni = BiLoadIni;
    g_bi_api.InsertActor = BiInsertActor;
    g_bi_api.InsertAt = BiInsertAt;
    g_bi_api.OwnerBusy = BiOwnerBusy;
    g_bi_api.BarHideKind = BiBarHideKind;
    g_bi_api.GaugeIds = BiGaugeIds;
    g_bi_api.Bar2Id = BiBar2Id;
    g_bi_api.Disarm = BiDisarm;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandle(NULL);
        GetModuleFileNameA(0, g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        LogStart();
        GrInit(B, BiFileLog);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
