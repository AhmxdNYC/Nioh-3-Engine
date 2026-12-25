// Nioh3ExtraWeapons.dll (TASK #197465, human #197461: Extra weapon slots is its own mod). Game half: extra_weapons_game.h.
// Batch F (tools plan S23): no Training. Core v4 ticks it every frame (common/mod_tick.h); it reads its own settings, the pads, the
// player's move and starts the swap move itself (the same game functions Training used: 358528 / 66C4A8, found by byte pattern
// through Grva / GrFn). It patches no game code (calls and one data flag only), so it claims no hook site.
// The Extra Weapons tab: manifest rows + its own "Weapon slots" page provider (page.ExtraWeapons, ew_pages.h); no other mod calls the Nioh3ExtraWeapons_Ew* exports.
// Settings: its own Nioh3ExtraWeapons.ini next to the DLL; the first start takes [ExtraWeapons] over from Nioh3Training.ini once
// (common/own_ini.h), so users keep theirs (Enabled, Control, the Samurai / Ninja lists, pending restores).
#define N3_EXTRAWEAPONS_DLL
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
#define N3_LOG_NAME "Nioh3ExtraWeapons"  // its own log, not the shared Nioh3Training.log name (2.0.28)
#include "../common/mod_base.h"
#include "../common/addr_ahead.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../shared/pattern_skip.h"
#include "../shared/n3modules.h"
#include "../common/own_ini.h"
#include "../common/ini_watch.h"      // the settings, read by the log thread
#include "../common/input_link.h"     // the controllers, from the Input tool
#include "../common/mod_tick.h"
#include "../shared/abi/trips_abi.h"  // N3CTX_TRIP_KEEPGEAR
#include "extra_weapons_calc.h"  // EwTripWaits

static int GateMenuOpen(void) { return MtMenuOpen(); }
// [ExtraWeapons] WaitInModTrips (default 1, its own manifest row): wait while a mod arena trip runs (the trip keeps the player's gear and
// a sandbox arena's scripts may re-equip). The trip state is the Core Fight Context key N3CTX_TRIP_KEEPGEAR (shared/abi/trips_abi.h: a trip or
// a gear-stripping world; the gear-only value is no wait), written by the Trips tool for every trip whoever asked for it. No Trips tool = 0, no wait.
static volatile LONG g_ew_kgwait = 1;
static int EwModTripWait(void) {
    if (!g_ew_kgwait || !g_mt_core || !g_mt_core->ctx_get) return 0;
    return EwTripWaits(g_mt_core->ctx_get(N3CTX_TRIP_KEEPGEAR, 0));
}
// The player's current move (the game's reader 358528) and a forced move start (SetActionID forced transition 66C4A8): the same game
// functions Training's boss moves use (training_ki_break.h), each found by byte pattern; GrFn returns 0 = skipped on a build without it.
static uint32_t IhReadAction(uint64_t ctrl) { return ((uint32_t (*)(uint64_t))GrFn(0x358528))(ctrl); }
static void DrForceNative(uint64_t ctrl, uint32_t id) { ((void (*)(uint64_t, uint64_t, uint64_t, float))GrFn(0x66C4A8))(ctrl, (uint64_t)id, 0, 0.0f); }

#include "extra_weapons_game.h"
#include "../n3engine/src/core_api.h"
#include "../shared/start_line.h"
#include "../shared/abi/n3svc.h"
#include "ew_pages.h"  // "page.ExtraWeapons": Weapon slots in the Extra Weapons' own tab (Page Provider)
#include "../shared/n3abort.h"

// Core tick (game thread, every frame, also while the Mods page has the mod off: turning it off must still put weapons 1 / 2 back,
// so the off state reads as Enabled 0 and EwTick runs its restore). The Mods tab rows write Enabled / Control straight into the ini
// (manifest.ini): picked up when the file changed.
static volatile LONG g_ew_ini_on, g_ew_ini_ctrl, g_ew_ini_kgw = 1, g_ew_ini_fla = 1;  // the file's values
static void EwIniRead(const char* ini) {
    InterlockedExchange(&g_ew_ini_on, GetPrivateProfileIntA("ExtraWeapons", "Enabled", 0, ini) ? 1 : 0);
    InterlockedExchange(&g_ew_ini_ctrl, GetPrivateProfileIntA("ExtraWeapons", "Control", 0, ini) == 1 ? 1 : 0);
    InterlockedExchange(&g_ew_ini_kgw, GetPrivateProfileIntA("ExtraWeapons", "WaitInModTrips", 1, ini) ? 1 : 0);
    InterlockedExchange(&g_ew_ini_fla, GetPrivateProfileIntA("ExtraWeapons", "DirectFlash", 1, ini) ? 1 : 0);
}
static IniWatch g_ew_w = {.read = EwIniRead, .every = 250};
static void EwWork(void) { IniWatchPoll(&g_ew_w); }  // the log thread (LogAlso)
static void EwCoreTick(void* ctx) {
    (void)ctx;
    static LONG iniOn, seen; static int modWas = 1;
    LogAlsoHere();
    if (IniWatchNew(&g_ew_w, &seen)) {
        const LONG on = g_ew_ini_on, ctrl = g_ew_ini_ctrl, kgw = g_ew_ini_kgw, fla = g_ew_ini_fla;
        if (kgw != g_ew_kgwait) { InterlockedExchange(&g_ew_kgwait, kgw); Log("EXTRA WEAPONS: WaitInModTrips %d (Mods tab)", (int)kgw); }
        if (fla != g_ew_flOn) { InterlockedExchange(&g_ew_flOn, fla); Log("EXTRA WEAPONS: DirectFlash %d (Mods tab)", (int)fla); }
        if (on != iniOn) { iniOn = on; if (MtModOn()) { InterlockedExchange(&g_ew_on, on); Log("EXTRA WEAPONS: Enabled %d (Mods tab)", (int)on); } }
        if (ctrl != g_ew_ctrl) { InterlockedExchange(&g_ew_ctrl, ctrl); Log("EXTRA WEAPONS: Control %d (Mods tab)", (int)ctrl); }
    }
    const int modOn = MtModOn();
    if (modOn != modWas) {
        modWas = modOn;
        iniOn = g_ew_ini_on;
        InterlockedExchange(&g_ew_on, modOn ? iniOn : 0);  // off on the Mods page = Enabled 0 for this session (the ini keeps the player's choice)
        Log("EXTRA WEAPONS: %s on the Mods page", modOn ? "turned on" : "turned off (weapons 1 / 2 go back)");
    }
    if (g_ew_status < 0) return;
    __try { EwTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("EXTRA WEAPONS tick exception %08lX - off for this session", GetExceptionCode()); InterlockedExchange(&g_ew_status, -1); }
}

// The Extra Weapons tab (menu thread). Same contracts as the old Nioh3Training_Ew* exports.
__declspec(dllexport) int Nioh3ExtraWeapons_EwGet(int what) { return Nioh3Training_EwGet(what); }
__declspec(dllexport) int Nioh3ExtraWeapons_EwSet(int what, int v) { return Nioh3Training_EwSet(what, v); }
__declspec(dllexport) int Nioh3ExtraWeapons_EwSnapshot(EwSnap* out, int size) { return Nioh3Training_EwSnapshot(out, size); }
__declspec(dllexport) int Nioh3ExtraWeapons_EwSetRing(int style, int pos, int bagIdx) { return Nioh3Training_EwSetRing(style, pos, bagIdx); }
__declspec(dllexport) int Nioh3ExtraWeapons_EwName(int itemId, char* out, int cap) { return Nioh3Training_EwName(itemId, out, cap); }
// Training's 'ew' / 'ew 2 <bag>' command probe (Nioh3Training.cmd, game thread): log what this feature reads.
__declspec(dllexport) void Nioh3ExtraWeapons_Cmd(int mode, long long arg) { EwCmd(mode, arg); }

__declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "ExtraWeapons", Log);
    GrAheadStart("ExtraWeapons");  // no game code search on a game thread later
    {   // own ini
        char ini[MAX_PATH]; OwnIniPath((const void*)&EwCoreTick, "Nioh3ExtraWeapons.ini", ini);
        // WaitInModTrips is new: its first value is what Extra Weapons always did with Training (wait during a mod trip), written once
        if (GetPrivateProfileIntA("ExtraWeapons", "WaitInModTrips", -1, ini) < 0) WritePrivateProfileStringA("ExtraWeapons", "WaitInModTrips", "1", ini);
        g_ew_kgwait = GetPrivateProfileIntA("ExtraWeapons", "WaitInModTrips", 1, ini) ? 1 : 0;
        if (GetPrivateProfileIntA("ExtraWeapons", "DirectFlash", -1, ini) < 0) WritePrivateProfileStringA("ExtraWeapons", "DirectFlash", "1", ini);  // new key, on
        g_ew_flOn = GetPrivateProfileIntA("ExtraWeapons", "DirectFlash", 1, ini) ? 1 : 0;
        EwLoadIni(ini);
        g_ew_ini_on = g_ew_on;
        IniWatchFile(&g_ew_w, ini); LogAlso(EwWork);
    }
    MtStart(api, "ExtraWeapons", 420, EwCoreTick, 0);
    if (!MtModOn()) InterlockedExchange(&g_ew_on, 0);
    const EwPagesData d = {Nioh3Training_EwSnapshot, Nioh3Training_EwSetRing, Nioh3Training_EwName, Log};
    Log("EXTRA WEAPONS: Weapon slots page %s", EwPagesPublish((const Nioh3CoreApi*)api, &d) ? "published (page.ExtraWeapons)" : "not published (no Core v4)");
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
        g_gr_mod = "ExtraWeapons";
        Log("Nioh3ExtraWeapons loaded, base %p", (void*)B);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
