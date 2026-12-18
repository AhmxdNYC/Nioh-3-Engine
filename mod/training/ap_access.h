// Training side of the Arts Proficiency Info split (TASK #197465, human #197461).
// Included once from ap_info_game.h, after the tracker's statics. The tracker stays in Training;
// the panel is Nioh3ArtsProficiency.dll. A missing DLL logs once: no panel, tracking and the style meter keep working.
#ifndef N3_AP_ACCESS_H
#define N3_AP_ACCESS_H
#include "ap_track.h"
#include "../shared/ap_host.h"
#include "../shared/n3modules.h"

static ArtsProficiencyApi* g_ap_api;
static int g_ap_miss;
static volatile LONG g_ap_info_off;
static HWND g_ap_wnd_off;
#define g_ap_info (*(g_ap_api && g_ap_api->info ? g_ap_api->info : &g_ap_info_off))
#define g_ap_wnd (*(g_ap_api && g_ap_api->wnd ? g_ap_api->wnd : &g_ap_wnd_off))

static void ApEnsure(void) {
    if (g_ap_api || g_ap_miss) return;
    HMODULE m = GetModuleHandleW(L"Nioh3ArtsProficiency.dll");
    if (!m) m = N3ModA("Nioh3ArtsProficiency");
    ArtsProficiencyApi* (*getApi)(void) = m ? (ArtsProficiencyApi* (*)(void))GetProcAddress(m, "Nioh3ArtsProficiency_GetApi") : 0;
    void (*attach)(const ApHost*) = m ? (void (*)(const ApHost*))GetProcAddress(m, "Nioh3ArtsProficiency_Attach") : 0;
    if (!getApi || !attach) {
        g_ap_miss = 1;
        Log("ARTS PROFICIENCY: Nioh3ArtsProficiency.dll is not loaded; no Info panel (tracking stays on)");
        return;
    }
    ApHost h;
    memset(&h, 0, sizeof h);
    h.version = N3_AP_HOST_VERSION;
    h.ap = &g_ap;
    h.lock = &g_ap_lock;
    h.ver = &g_ap_ver;
    h.ok = &g_ap_ok;
    h.step_ms = &g_cfg_ap_step_ms;
    h.step_pct10 = &g_cfg_ap_step_pct10;
    h.GateMenuOpen = GateMenuOpen;
    attach(&h);
    ArtsProficiencyApi* api = getApi();
    if (!api || api->version != N3_AP_VERSION) {
        g_ap_miss = 1;
        Log("ARTS PROFICIENCY: Nioh3ArtsProficiency.dll table version differs; no Info panel");
        return;
    }
    g_ap_api = api;
}
__attribute__((noinline)) static void ApPanelLoadIni(const char* ini) { ApEnsure(); if (g_ap_api && g_ap_api->LoadIni) g_ap_api->LoadIni(ini); }
__attribute__((noinline)) static void ApPanelTick(void) { if (g_ap_api && g_ap_api->Tick) g_ap_api->Tick(); }
#endif
