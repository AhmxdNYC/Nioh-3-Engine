// Training side of the Player Log split (TASK #197465, human #197461).
// Included once from training_ki_break.h, where player/player_log.h used to be. Call sites keep PlTick / PlLoadIni / PlOff.
// A missing Nioh3PlayerLog.dll logs once and nothing is recorded.
#ifndef N3_PL_ACCESS_H
#define N3_PL_ACCESS_H
#include "../shared/pl_host.h"
#include "../shared/n3modules.h"

static PlayerLogApi* g_pl_api;
static int g_pl_miss;
static uint32_t ActIdOf(uint64_t ctrl);   // training_nofinisher.h
static int SmWeaponSlot(void);            // sm_access.h
N3T_API int Nioh3Training_Version(void);  // training_pipes.h
static int PlHostVersion(void) { return Nioh3Training_Version(); }

static void PlEnsure(void) {
    if (g_pl_api || g_pl_miss) return;
    HMODULE m = GetModuleHandleW(L"Nioh3PlayerLog.dll");
    if (!m) m = N3ModA("Nioh3PlayerLog");
    PlayerLogApi* (*getApi)(void) = m ? (PlayerLogApi* (*)(void))GetProcAddress(m, "Nioh3PlayerLog_GetApi") : 0;
    void (*attach)(const PlHost*) = m ? (void (*)(const PlHost*))GetProcAddress(m, "Nioh3PlayerLog_Attach") : 0;
    if (!getApi || !attach) {
        g_pl_miss = 1;
        Log("PLAYERLOG: Nioh3PlayerLog.dll is not loaded; no Nioh3PlayerLog.txt");
        return;
    }
    PlHost h;
    memset(&h, 0, sizeof h);
    h.version = N3_PL_HOST_VERSION;
    h.ActIdOf = ActIdOf;
    h.ControllerFeaturesOn = ControllerFeaturesOn;
    h.TrainingVersion = PlHostVersion;
    h.WeaponSlot = SmWeaponSlot;
    attach(&h);
    PlayerLogApi* api = getApi();
    if (!api || api->version != N3_PL_VERSION) {
        g_pl_miss = 1;
        Log("PLAYERLOG: Nioh3PlayerLog.dll table version differs; no Nioh3PlayerLog.txt");
        return;
    }
    g_pl_api = api;
}
__attribute__((noinline)) static void PlLoadIni(const char* ini) { PlEnsure(); if (g_pl_api && g_pl_api->LoadIni) g_pl_api->LoadIni(ini); }
__attribute__((noinline)) static void PlTick(void) { if (g_pl_api && g_pl_api->Tick) g_pl_api->Tick(); }
__attribute__((noinline)) static void PlOff(void) { if (g_pl_api && g_pl_api->Off) g_pl_api->Off(); }
#endif
