// Nioh3PlayerLog.dll (TASK #197465, human #197461). Body: player_log_game.h.
// Batch F (tools plan S23): no Training. Core v4 ticks it every frame (common/mod_tick.h); it reads its own settings, the player's
// action id (ActIdOf below) and the active weapon slot (common/weapon_slot_read.h) itself.
// 2.0.28 (user): part of logging and data sharing, on by default. A hidden Tool=1 tool (Mods\Tools\PlayerLog, tools/README-tools.md):
// always loaded, no Mods-page row, no Forge card, no tab, never tied to another mod. [Record] PlayerLog / PlayerClock default to 1;
// they stay only as a hidden opt-out in its own Nioh3PlayerLog.ini next to the DLL (0 = off, re-read when the file changed). Nothing is
// taken over from Nioh3Training.ini (the old shipped value there was 0). The file has a 20 MB cap per part (player_log_cap_calc.h).
// Nioh3PlayerLog_Get / _Set stay exported for EngineFix's old menu code. No call into any other mod (rule 13).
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
#define N3_LOG_NAME "Nioh3PlayerLog"  // its own log, not the shared Nioh3Training.log name (2.0.28)
#include "../common/mod_base.h"
#include "../common/addr_ahead.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../shared/pattern_skip.h"
#include "../shared/n3modules.h"
#include "../common/own_ini.h"         // OwnIniPath: Nioh3PlayerLog.ini beside the DLL
#include "../common/ini_watch.h"       // the settings, read by the log thread
#include "../common/input_link.h"      // the controllers, from the Input tool
#include "player_log_cap_calc.h"        // PL_CAP_BYTES, PlRollDue, PlPadFirst
#include "../shared/ef_ctx_keys.h"       // EngineFix state as Core ctx keys (audit #25), not its ini / exports
#include "../common/mod_tick.h"
#define N3_WS_TAG "PLAYERLOG"
#define N3_WS_PSKIP_MOD "PlayerLog"
#define N3_WS_PSKIP_KEY "PlayerLog"
#include "../common/weapon_slot_read.h"  // SmWeaponSlot (#127057), resolved once on a worker thread

// The player's action id: dword [[ctrl+0xE8]] (same read as boss moves; training_nofinisher.h / meterhost.c). 0xFFFFFFFF = unreadable.
static __attribute__((noinline)) uint32_t ActIdOf(uint64_t ctrl) {
    uint64_t p = 0;
    if (!ctrl || !Rd64(ctrl + 0xE8, &p)) return 0xFFFFFFFFu;
    if (!p) return 0xFFFF;
    __try { return *(volatile uint32_t*)p; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0xFFFFFFFFu; }
}

#include "player_log_game.h"
#include "../shared/start_line.h"
#include "../shared/n3abort.h"


static void PlLoadIni(const char* ini) {
    g_cfg_plog = GetPrivateProfileIntA("Record", "PlayerLog", 1, ini); Log("PLAYERLOG (#122228): [Record] PlayerLog %d", g_cfg_plog);
    g_cfg_pclk = GetPrivateProfileIntA("Record", "PlayerClock", 1, ini); Log("PLAYERLOG (#127933): [Record] PlayerClock %d", g_cfg_pclk);
    snprintf(g_pl_ini, sizeof g_pl_ini, "%s", ini);  // #128100 menu row
}
// Own ini beside the DLL. 2.0.28 always-on: a [Record] PlayerLog / PlayerClock = 0 written there before the ruling (the batch F move
// from Training's ini, whose shipped value was 0) is dropped once ([Migrated] AlwaysOn = 1); a 0 written after that is the player's opt-out.
static void PlCoreTick(void* ctx);
static void PlLoadOwnIni(void) {
    char ini[MAX_PATH]; OwnIniPath((const void*)&PlCoreTick, "Nioh3PlayerLog.ini", ini);
    if (!GetPrivateProfileIntA("Migrated", "AlwaysOn", 0, ini)) {
        WritePrivateProfileStringA("Record", "PlayerLog", NULL, ini);
        WritePrivateProfileStringA("Record", "PlayerClock", NULL, ini);
        WritePrivateProfileStringA("Migrated", "AlwaysOn", "1", ini);
        Log("PLAYERLOG: 2.0.28 always-on logging: [Record] defaults to 1 (set PlayerLog / PlayerClock = 0 in %s to opt out)", ini);
    }
    PlLoadIni(ini);
}
static IniWatch g_pl_w = {.read = PlIniRead, .every = 1000};
static void PlWork(void) { IniWatchPoll(&g_pl_w); PlwWork(); }  // the log thread (LogAlso)
// Core tick (game thread, every frame; not gated: a tool, part of logging). The hidden opt-out keys count a moment after the file changed.
static void PlCoreTick(void* ctx) {
    (void)ctx;
    static LONG seen;
    LogAlsoHere();
    if (IniWatchNew(&g_pl_w, &seen)) {
        const int lg = (int)g_pl_ini_log, ck = (int)g_pl_ini_clk;
        if (lg != g_cfg_plog || ck != g_cfg_pclk) {
            g_cfg_plog = lg; g_cfg_pclk = ck;
            if (!lg && !ck) PlwFlush();
            Log("PLAYERLOG: [Record] PlayerLog %d PlayerClock %d (ini changed)", lg, ck);
        }
    }
    __try { PlTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_cfg_plog = 0; g_cfg_pclk = 0; Log("PLAYERLOG tick exception %08lX - off", GetExceptionCode()); IniWatchAgain(&g_pl_w); }
}

__declspec(dllexport) int Nioh3PlayerLog_Get(void) { return PlayerLogGet(); }
__declspec(dllexport) int Nioh3PlayerLog_Set(int on) { return PlayerLogSet(on); }

__declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "PlayerLog", Log);
    GrAheadStart("PlayerLog");  // no game code search on a game thread later
    PlLoadOwnIni();  // the menu row reads it before the first tick
    IniWatchFile(&g_pl_w, g_pl_ini); LogAlso(PlWork);
    MtStart(api, "PlayerLog", 430, PlCoreTick, 0);  // not gated: a tool, part of logging, always on (no [Mods] row)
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
        g_gr_mod = "PlayerLog";
        Log("Nioh3PlayerLog loaded, base %p", (void*)B);
    } else if (reason == DLL_PROCESS_DETACH) {
        PlwAtDetach();
        LogFlushAtDetach();
    }
    return TRUE;
}
