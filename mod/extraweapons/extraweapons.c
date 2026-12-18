// Nioh3ExtraWeapons.dll (TASK #197465, human #197461: Extra weapon slots is its own mod). Bodies stay in extra_weapons_game.h.
// The common loader maps this before Training. Training's pump calls LoadIni / Tick / Cmd through ExtraWeaponsApi;
// Boss Rematch's Player > Extra weapon slots page calls the Nioh3ExtraWeapons_Ew* exports. A missing DLL hides the page.
// Settings stay in Nioh3Training.ini [ExtraWeapons], so users keep theirs.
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
#include "../common/mod_base.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../shared/pattern_skip.h"
#include "../shared/ew_host.h"

static EwHost g_ew_host;
typedef DWORD (WINAPI *SmXgsFn)(DWORD, void*);
static int GateMenuOpen(void) { return g_ew_host.GateMenuOpen ? g_ew_host.GateMenuOpen() : 0; }
static int GatePadSnapButtons(SmXgsFn x) { return g_ew_host.GatePadSnapButtons ? g_ew_host.GatePadSnapButtons((void*)x) : 0; }
static int ControllerFeaturesOn(void) { return g_ew_host.ControllerFeaturesOn ? g_ew_host.ControllerFeaturesOn() : 1; }
static int Nioh3Training_KeepGear(void) { return g_ew_host.KeepGear ? g_ew_host.KeepGear() : 0; }
// No host = no Training: no move read (the swap waits) and no forced move.
static uint32_t IhReadAction(uint64_t ctrl) { return g_ew_host.ReadAction ? g_ew_host.ReadAction(ctrl) : 0; }
static void DrForceNative(uint64_t ctrl, uint32_t id) { if (g_ew_host.ForceAction) g_ew_host.ForceAction(ctrl, id); }

#include "../training/extra_weapons_game.h"

static void EwOff(void) { InterlockedExchange(&g_ew_status, -1); }
// Mods tab rows write Nioh3Training.ini directly (manifest.ini): pick up Enabled / Control once a second, like the page's EwSet does.
static void EwIniPoll(void) {
    static DWORD t;
    const DWORD now = GetTickCount();
    if (!g_ew_ini[0] || now - t < 1000) return;
    t = now;
    const LONG on = GetPrivateProfileIntA("ExtraWeapons", "Enabled", 0, g_ew_ini) ? 1 : 0;
    const LONG ctrl = GetPrivateProfileIntA("ExtraWeapons", "Control", 0, g_ew_ini) == 1 ? 1 : 0;
    if (on != g_ew_on) { InterlockedExchange(&g_ew_on, on); Log("EXTRA WEAPONS: Enabled %d (Mods tab)", (int)on); }
    if (ctrl != g_ew_ctrl) { InterlockedExchange(&g_ew_ctrl, ctrl); Log("EXTRA WEAPONS: Control %d (Mods tab)", (int)ctrl); }
}
static void EwTickApi(void) { EwIniPoll(); EwTick(); }
static ExtraWeaponsApi g_ew_api;

__declspec(dllexport) ExtraWeaponsApi* Nioh3ExtraWeapons_GetApi(void) {
    g_ew_api.version = N3_EXTRAWEAPONS_VERSION;
    g_ew_api.LoadIni = EwLoadIni;
    g_ew_api.Tick = EwTickApi;
    g_ew_api.Cmd = EwCmd;
    g_ew_api.Off = EwOff;
    return &g_ew_api;
}
__declspec(dllexport) void Nioh3ExtraWeapons_Attach(const EwHost* h) {
    if (!h || h->version != N3_EXTRAWEAPONS_HOST_VERSION) return;
    g_ew_host = *h;
}
// Boss Rematch menu (menu thread). Same contracts as the old Nioh3Training_Ew* exports.
__declspec(dllexport) int Nioh3ExtraWeapons_EwGet(int what) { return Nioh3Training_EwGet(what); }
__declspec(dllexport) int Nioh3ExtraWeapons_EwSet(int what, int v) { return Nioh3Training_EwSet(what, v); }
__declspec(dllexport) int Nioh3ExtraWeapons_EwSnapshot(EwSnap* out, int size) { return Nioh3Training_EwSnapshot(out, size); }
__declspec(dllexport) int Nioh3ExtraWeapons_EwSetRing(int style, int pos, int bagIdx) { return Nioh3Training_EwSetRing(style, pos, bagIdx); }
__declspec(dllexport) int Nioh3ExtraWeapons_EwName(int itemId, char* out, int cap) { return Nioh3Training_EwName(itemId, out, cap); }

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
        Log("Nioh3ExtraWeapons loaded, base %p", (void*)B);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
