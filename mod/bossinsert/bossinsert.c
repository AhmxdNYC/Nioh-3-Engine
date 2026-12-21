// Nioh3BossInsert.dll (TASK #195783; 2.0.28: its own mod, works with Training off).
// [BossInsert] (boss_insert_game.h): spawn one extra boss into a chosen mission once its area is ready. The boss comes from the Summon
// tool and its HP bar from the Bosses tool (Mods\Tools\Bosses, shared/abi/summon_abi.h / bosses_abi.h); this DLL ticks itself from
// Core (game thread) and reads its own ini (Mods\BossInsert\Nioh3BossInsert.ini; Training's old [BossInsert] keys are carried over
// once). Exports: Nioh3Mod_Init (Core), Nioh3BossInsert_InsertAt / _InsertActor (for tests and tools; no other mod calls them since
// 2.0.28, when Training dropped its forwarders).
#pragma clang diagnostic ignored "-Wunused-function"
#define N3_BOSSINSERT_DLL
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "../common/gamerva.h"
#include "../shared/hookchain.h"
#define N3_LOG_NAME "Nioh3BossInsert"  // its own log, not the shared Nioh3Training.log name (2.0.28)
#include "../common/mod_base.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../common/boss_spawn.h"        // ActorDeadNow
static int InSp(uint64_t a) { (void)a; return 0; }  // boss_hud_read.h: no Picture Scroll hint here
#include "../common/boss_hud_read.h"     // KbCollectHud: the native boss HUD rows (wall release: another boss alive)
#include "../common/stage_cells.h"       // MainCellId, CellStarOf, N3AreaObjPending (the ready gate)
#include "../shared/pattern_skip.h"
#include "../shared/n3modules.h"
#include "../n3engine/src/core_api.h"
#include "../shared/abi/n3svc.h"
#include "../shared/abi/bosses_abi.h"
#include "../shared/abi/summon_abi.h"
#define AS_LOG(...) Log(__VA_ARGS__)
#include "../common/arena/arena_scan.h"  // AsScan / AsArenaWall: the mission's own arena walls (WallRelease)

static const Nioh3CoreApi* g_core;
static const N3BossesApi* g_bs;
static const N3SummonApi* g_su;
static int g_bi_bar_on;
static volatile LONG g_bi_ready;
#define KB_MAX 4

#include "boss_insert_game.h"

static char g_bi_self[MAX_PATH];  // this DLL's folder (no trailing backslash)
static void BiIniPath(char out[MAX_PATH]) { snprintf(out, MAX_PATH, "%s\\Nioh3BossInsert.ini", g_bi_self); }
// Once: Training's old [BossInsert] section (Mods\Training\Nioh3Training.ini, else the root copy) when this ini lacks the key.
static const char* const kBiKeys[] = {"Enable", "Mission", "Chr", "X", "Y", "Z", "Yaw", "SettleMs", "HpBar", "GateProbe", "GateProbeRadius",
                                      "RewardProbe", "CollProbe", "WallRelease"};
static void BiMigrate(const char* ini) {
    if (GetPrivateProfileIntA("BossInsert", "Migrated", 0, ini) == 1) return;
    char root[MAX_PATH], old[MAX_PATH]; DWORD n = GetModuleFileNameA(0, root, sizeof root);
    if (!n || n >= sizeof root) return;
    { char* s = strrchr(root, '\\'); if (s) *s = 0; }
    snprintf(old, sizeof old, "%s\\Mods\\Training\\Nioh3Training.ini", root);
    if (GetFileAttributesA(old) == INVALID_FILE_ATTRIBUTES) snprintf(old, sizeof old, "%s\\Nioh3Training.ini", root);
    int copied = 0;
    if (GetFileAttributesA(old) != INVALID_FILE_ATTRIBUTES)
        for (size_t i = 0; i < sizeof kBiKeys / sizeof kBiKeys[0]; ++i) {
            char nv[64] = "", ov[64] = "";
            GetPrivateProfileStringA("BossInsert", kBiKeys[i], "", nv, sizeof nv, ini);
            GetPrivateProfileStringA("BossInsert", kBiKeys[i], "", ov, sizeof ov, old);
            if (nv[0] || !ov[0]) continue;
            WritePrivateProfileStringA("BossInsert", kBiKeys[i], ov, ini);
            ++copied;
        }
    WritePrivateProfileStringA("BossInsert", "Migrated", "1", ini);
    Log("BOSSINSERT: one-time move of [BossInsert] from %s done (%d key(s) carried over); [BossInsert] Migrated=1", old, copied);
}

static void BiCoreTick(void* ctx) {
    (void)ctx;
    if (!g_bi_ready) return;
    __try { BossInsertTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("BOSSINSERT tick exception %08lX, off", GetExceptionCode()); BiDisarm(); }  // TASK #153750
}
static void BiArenaRow(const AsRow* r, void* ctx) { (void)r; (void)ctx; }  // rows are not used: only the walls the scan fills
static DWORD WINAPI BiReadyThread(LPVOID p) {
    (void)p;
    static const uint32_t kSent[] = {0x47514D0, 0x45B9E58};  // the mission manager, the stage manager: decrypted once both resolve
    const DWORD t0 = GetTickCount(); int ready = 0;
    while (!(ready = GrCodeReady(kSent, 2)) && GetTickCount() - t0 < 120000) Sleep(250);
    Log("BOSSINSERT: %s after %lu ms", ready ? "game code decrypted" : "decrypt wait gave up", (unsigned long)(GetTickCount() - t0));
    GrVerify();
    char ini[MAX_PATH]; BiIniPath(ini);
    BiMigrate(ini);
    BiLoadIni(ini);
    if (g_cfg_bi && g_cfg_bi_wr) {  // TASK #156432: the mission's own arena walls, from the game data (only when an insert is set up)
        char game[MAX_PATH]; DWORD n = GetModuleFileNameA(0, game, sizeof game);
        if (n && n < sizeof game) { char* s = strrchr(game, '\\'); if (s) *s = 0; AsScan(game, BiArenaRow, 0); }
    }
    g_bs = (const N3BossesApi*)N3SvcGet(g_core, N3_BOSSES_SVC, 1);
    g_su = (const N3SummonApi*)N3SvcGet(g_core, N3_SUMMON_SVC, 1);
    if (g_cfg_bi && g_core && g_core->svc_acquire) {
        if (g_bs) g_core->svc_acquire(N3_BOSSES_SVC, "BossInsert");
        if (g_su) g_core->svc_acquire(N3_SUMMON_SVC, "BossInsert");
    }
    InterlockedExchange(&g_bi_ready, 1);
    const int t = NIOH3_CORE_HAS_V4(g_core) && g_core->tick_add ? g_core->tick_add(130, BiCoreTick, 0, 0, "BossInsert") : 0;
    Log("BOSSINSERT: Summon tool %s, Bosses tool %s, own tick %s", g_su ? "bound" : "NOT loaded (no insert)", g_bs ? "bound" : "NOT loaded (no HP bar)",
        t ? "on" : "REFUSED / no v4 Core (no insert)");
    return 0;
}

__declspec(dllexport) int Nioh3BossInsert_InsertAt(uint32_t mission, float x, float y, float z, float yaw, uint32_t chr) {
    const int r = BiInsertAt(mission, x, y, z, yaw, chr);
    if (r && g_core && g_core->svc_acquire) {  // armed at run time: the tools stay live for it
        static volatile LONG once;
        if (!InterlockedExchange(&once, 1)) { g_core->svc_acquire(N3_BOSSES_SVC, "BossInsert"); g_core->svc_acquire(N3_SUMMON_SVC, "BossInsert"); }
    }
    return r;
}
__declspec(dllexport) uint64_t Nioh3BossInsert_InsertActor(void) { return BiInsertActor(); }

__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    g_core = NIOH3_CORE_HAS_V4(api) ? api : NULL;
    { HANDLE t = CreateThread(0, 0, BiReadyThread, 0, 0, 0); if (t) CloseHandle(t); }
    if (!g_core) Log("BOSSINSERT: Core without the v4 tool registry: no Summon / Bosses tools, no insert");
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandle(NULL);
        GetModuleFileNameA(h, g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        memcpy(g_bi_self, g_dir, sizeof g_bi_self);
        LogStart();
        GrInit(B, Log);
        g_gr_mod = "BossInsert";
        Log("Nioh3BossInsert loaded, base %p", (void*)B);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
