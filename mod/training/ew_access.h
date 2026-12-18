// Training side of the Extra Weapons split (TASK #197465, human #197461).
// Included once from training_field.h, where extra_weapons_game.h used to be.
// Call sites keep EwLoadIni / EwTick / EwCmd. A missing Nioh3ExtraWeapons.dll logs once and those calls do nothing.
#ifndef N3_EW_ACCESS_H
#define N3_EW_ACCESS_H
#include "../shared/ew_host.h"
#include "../shared/n3modules.h"

static ExtraWeaponsApi* g_ew_api;
static int g_ew_miss;

static uint32_t EwHostReadAction(uint64_t ctrl) { return IhReadAction(ctrl); }
static void EwHostForceAction(uint64_t ctrl, uint32_t id) { DrForceNative(ctrl, id); }
static int EwHostPadSnap(void* x) { return GatePadSnapButtons((SmXgsFn)x); }

static void EwEnsure(void) {
    if (g_ew_api || g_ew_miss) return;
    HMODULE m = GetModuleHandleW(L"Nioh3ExtraWeapons.dll");
    if (!m) m = N3ModA("Nioh3ExtraWeapons");
    ExtraWeaponsApi* (*getApi)(void) = m ? (ExtraWeaponsApi* (*)(void))GetProcAddress(m, "Nioh3ExtraWeapons_GetApi") : 0;
    void (*attach)(const EwHost*) = m ? (void (*)(const EwHost*))GetProcAddress(m, "Nioh3ExtraWeapons_Attach") : 0;
    if (!getApi || !attach) {
        g_ew_miss = 1;
        Log("EXTRA WEAPONS: Nioh3ExtraWeapons.dll is not loaded; extra weapon slots stay off");
        return;
    }
    EwHost h;
    memset(&h, 0, sizeof h);
    h.version = N3_EXTRAWEAPONS_HOST_VERSION;
    h.GateMenuOpen = GateMenuOpen;
    h.GatePadSnapButtons = EwHostPadSnap;
    h.ControllerFeaturesOn = ControllerFeaturesOn;
    h.KeepGear = Nioh3Training_KeepGear;
    h.ReadAction = EwHostReadAction;
    h.ForceAction = EwHostForceAction;
    attach(&h);
    ExtraWeaponsApi* api = getApi();
    if (!api || api->version != N3_EXTRAWEAPONS_VERSION) {
        g_ew_miss = 1;
        Log("EXTRA WEAPONS: Nioh3ExtraWeapons.dll table version differs; extra weapon slots stay off");
        return;
    }
    g_ew_api = api;
}

__attribute__((noinline)) static void EwLoadIni(const char* ini) { EwEnsure(); if (g_ew_api && g_ew_api->LoadIni) g_ew_api->LoadIni(ini); }
__attribute__((noinline)) static void EwTick(void) { if (g_ew_api && g_ew_api->Tick) g_ew_api->Tick(); }
__attribute__((noinline)) static void EwCmd(int mode, long long arg) {
    EwEnsure();
    if (g_ew_api && g_ew_api->Cmd) g_ew_api->Cmd(mode, arg);
    else Log("CMD ew: Nioh3ExtraWeapons.dll is not loaded");
}
__attribute__((noinline)) static void EwOff(void) { if (g_ew_api && g_ew_api->Off) g_ew_api->Off(); }
#endif
