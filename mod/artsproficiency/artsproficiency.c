// Nioh3ArtsProficiency.dll (TASK #197465, human #197461: Arts Proficiency Info is its own mod). Panel body: ap_panel_game.h.
// Batch F (tools plan S23): no Training. Core v4 ticks it every frame (common/mod_tick.h) and it runs its own read-only AP tracker
// (common/ap_tracker.h, the same code the style meter host runs for its points multiplier). Run reset: a death or a load (the
// tracker), and a boss fight start = the game's boss HP bar going from no boss to a boss (ap_track_calc.h ApBossBarEdge,
// common/boss_hud_read.h). Boss Rematch's Player row calls Nioh3ArtsProficiency_InfoGet/Set. Settings: its own Nioh3ArtsProficiency.ini
// next to the DLL ([ArtsProficiency] Info / InfoSize / InfoX / InfoY / InfoOpacity, StepPct / StepSec) (common/own_ini.h). The colours are a mod of their own: mod/combatcolors.
#define N3_ARTSPROFICIENCY_DLL
#define N3T_API static
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../common/gamerva.h"
#include "../shared/hookchain.h"
#define N3_LOG_NAME "Nioh3ArtsProficiency"  // its own log, not the shared Nioh3Training.log name (2.0.28)
#include "../common/mod_base.h"
#include "../common/addr_ahead.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../common/boss_spawn.h"      // ActorDeadNow (the tracker's death check)
#include "../common/own_ini.h"
#include "../common/ini_watch.h"  // the settings, read by the log thread
#include "../common/mod_tick.h"
static int InSp(uint64_t a) { (void)a; return 0; }  // boss_hud_read.h: no spawns of our own
#include "../common/boss_hud_read.h"
#include "../common/ap_tracker.h"
#include "ap_panel_game.h"
#include "../shared/start_line.h"
#include "../shared/n3abort.h"

// Core tick (game thread, every frame while the Mods page has the mod on). The tracker runs only while the panel is on.
// The Mods tab rows write [ArtsProficiency] Info and the place (ap_place.h) straight into the ini (manifest.ini): re-read when the file changed.
static volatile LONG g_ap_ini_info;  // the file's value
static void ApIniRead(const char* ini) { InterlockedExchange(&g_ap_ini_info, GetPrivateProfileIntA("ArtsProficiency", "Info", 0, ini) ? 1 : 0); N3OvpLoad(&g_ap_place, ini); }
static IniWatch g_ap_w = {.read = ApIniRead, .every = 250};
static void ApWork(void) { IniWatchPoll(&g_ap_w); }  // the log thread (LogAlso)
static void ApCoreTick(void* ctx) {
    (void)ctx;
    static DWORD tBoss; static LONG seen; static int bossPrev;
    const DWORD now = GetTickCount();
    LogAlsoHere();
    if (IniWatchNew(&g_ap_w, &seen)) {
        const LONG on = g_ap_ini_info;
        if (on != g_ap_info) { InterlockedExchange(&g_ap_info, on); Log("ARTS PROFICIENCY: info panel %s (Mods tab)", on ? "on" : "off"); }
    }
    if (!g_ap_info) { bossPrev = 0; return; }
    if (now - tBoss >= 250) {  // the boss bar rows: 4 times a second is enough for a run reset
      tBoss = now; uint64_t a[8]; int n = 0; __try { n = KbCollectHud(a, 8, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { n = 0; }
      if (ApBossBarEdge(&bossPrev, n)) ApNewRun("boss fight start (boss HP bar)"); }
    __try { ApTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("ARTS PROFICIENCY tick exception %08lX - off for this session", GetExceptionCode()); g_ap_ok = 0; }
    ApPanelTick();  // starts the panel's draw thread once the panel is on
}

// Boss Rematch Player row (menu thread). Same contracts as the old Nioh3Training_ApInfoGet / _ApInfoSet.
__declspec(dllexport) int Nioh3ArtsProficiency_InfoGet(void) { return ApInfoGet(); }
__declspec(dllexport) int Nioh3ArtsProficiency_InfoSet(int on) { return ApInfoSet(on); }

__declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "ArtsProficiency", Log);
    GrAheadStart("ArtsProficiency");  // no game code search on a game thread later
    {   // own ini
        char ini[MAX_PATH]; OwnIniPath((const void*)&ApCoreTick, "Nioh3ArtsProficiency.ini", ini);
        ApLoadIni(ini); ApPanelLoadIni(ini);
        IniWatchFile(&g_ap_w, ini); LogAlso(ApWork);
    }
    MtStart(api, "ArtsProficiency", 410, ApCoreTick, 1);
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandleA(0);
        N3P_EngineExeA(g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        LogStart();
        GrInit(B, Log);
        g_gr_mod = "ArtsProficiency";
        Log("Nioh3ArtsProficiency loaded, base %p", (void*)B);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
