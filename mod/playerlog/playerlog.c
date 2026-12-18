// Nioh3PlayerLog.dll (TASK #197465, human #197461: the Player log is its own mod). Body: training/player/player_log.h (unchanged logic).
// The common loader maps this before Training. Training's pump calls LoadIni / Tick through PlayerLogApi and hands over four reads
// (PlHost). EngineFix's Settings > Game 'Player log' row calls Nioh3PlayerLog_Get / _Set. Settings stay in Nioh3Training.ini [Record].
#define N3_PLAYERLOG_DLL
#define N3T_API static
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>
#include "../common/gamerva.h"
#include "../shared/hookchain.h"
#include "../common/mod_base.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../shared/pl_host.h"

static PlHost g_pl_host;
static uint32_t ActIdOf(uint64_t ctrl) { return g_pl_host.ActIdOf ? g_pl_host.ActIdOf(ctrl) : 0xFFFFFFFFu; }
static int ControllerFeaturesOn(void) { return g_pl_host.ControllerFeaturesOn ? g_pl_host.ControllerFeaturesOn() : 1; }
static int Nioh3Training_Version(void) { return g_pl_host.TrainingVersion ? g_pl_host.TrainingVersion() : 0; }
static int SmWeaponSlot(void) { return g_pl_host.WeaponSlot ? g_pl_host.WeaponSlot() : -1; }

#include "../training/player/player_log.h"

static void PlLoadIni(const char* ini) {
    g_cfg_plog = GetPrivateProfileIntA("Record", "PlayerLog", 0, ini); Log("PLAYERLOG (#122228): [Record] PlayerLog %d", g_cfg_plog);
    g_cfg_pclk = GetPrivateProfileIntA("Record", "PlayerClock", 0, ini); Log("PLAYERLOG (#127933): [Record] PlayerClock %d", g_cfg_pclk);
    snprintf(g_pl_ini, sizeof g_pl_ini, "%s", ini);  // #128100 menu row
}
static void PlOff(void) { g_cfg_plog = 0; g_cfg_pclk = 0; }
// Mods tab rows write [Record] PlayerLog / PlayerClock straight into Nioh3Training.ini (manifest.ini): re-read once a second.
static void PlTickApi(void) {
    static DWORD t;
    const DWORD now = GetTickCount();
    if (g_pl_ini[0] && now - t >= 1000) {
        t = now;
        const int lg = GetPrivateProfileIntA("Record", "PlayerLog", 0, g_pl_ini), ck = GetPrivateProfileIntA("Record", "PlayerClock", 0, g_pl_ini);
        if (lg != g_cfg_plog || ck != g_cfg_pclk) {
            g_cfg_plog = lg; g_cfg_pclk = ck;
            if (!lg && !ck && g_pl_f) fflush(g_pl_f);
            Log("PLAYERLOG: [Record] PlayerLog %d PlayerClock %d (Mods tab)", lg, ck);
        }
    }
    PlTick();
}

static PlayerLogApi g_pl_api;

__declspec(dllexport) PlayerLogApi* Nioh3PlayerLog_GetApi(void) {
    g_pl_api.version = N3_PL_VERSION;
    g_pl_api.LoadIni = PlLoadIni;
    g_pl_api.Tick = PlTickApi;
    g_pl_api.Off = PlOff;
    return &g_pl_api;
}
__declspec(dllexport) void Nioh3PlayerLog_Attach(const PlHost* h) {
    if (!h || h->version != N3_PL_HOST_VERSION) return;
    g_pl_host = *h;
}
// EngineFix menu row (menu thread). Same contracts as the old Nioh3Training_PlayerLogGet / _PlayerLogSet.
__declspec(dllexport) int Nioh3PlayerLog_Get(void) { return PlayerLogGet(); }
__declspec(dllexport) int Nioh3PlayerLog_Set(int on) { return PlayerLogSet(on); }

__declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    (void)api;
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandleA(0);
        GetModuleFileNameA(0, g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        LogStart();
        GrInit(B, Log);
        Log("Nioh3PlayerLog loaded, base %p", (void*)B);
    } else if (reason == DLL_PROCESS_DETACH) {
        if (g_pl_f) fflush(g_pl_f);
        LogFlushAtDetach();
    }
    return TRUE;
}
