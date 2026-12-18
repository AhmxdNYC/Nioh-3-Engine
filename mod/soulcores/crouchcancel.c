// Crouch cancel trainer, part of Nioh3SoulCores.dll (TASK #197465, human #197460: crouch cancel belongs to soul cores).
// Body: training/crouch_cancel_game.h (logic unchanged; pure part crouch_cancel.h, tests/crouch_cancel_test.c). C file next to
// soulcores.cpp in the same DLL. Training feeds the frame-probe step (CcApi.Feed) and owns the [CrouchCancel] On flag the probe
// gates read (CcHost.cc_on). The Boss Rematch 'Crouch cancel' row (Soul cores page) calls Nioh3SoulCores_CcGet / _CcSet.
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
#include "../shared/cc_host.h"
#include "../shared/gdi_stroke_text.h"
#include "../boss_numbers/boss_numbers.h"  // BnGeom: the 16:9 picture geometry and font size

static CcHost g_cc_host;
static volatile LONG g_cc_on_none;
#define g_cc_on (*(g_cc_host.cc_on ? g_cc_host.cc_on : &g_cc_on_none))
static int GateMenuOpen(void) { return g_cc_host.GateMenuOpen ? g_cc_host.GateMenuOpen() : 0; }
// Lines go to the Training log like the rest of Soul Cores (soulcores.cpp g_tr_log); no Training = the DLL's own log.
static void CcLog(const char* fmt, ...) {
    char b[512];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    if (g_cc_host.Log) g_cc_host.Log("%s", b);
    else Log("%s", b);
}
#define Log CcLog
#include "../training/crouch_cancel_game.h"
#undef Log

static CcApi g_cc_api;

__declspec(dllexport) CcApi* Nioh3SoulCores_CcGetApi(void) {
    g_cc_api.version = N3_CC_VERSION;
    g_cc_api.LoadIni = CcLoadIni;
    g_cc_api.Feed = CcFeedIn;
    return &g_cc_api;
}
__declspec(dllexport) void Nioh3SoulCores_CcAttach(const CcHost* h) {
    if (!h || h->version != N3_CC_HOST_VERSION) return;
    g_cc_host = *h;
}
// Boss Rematch row (menu thread). Same contracts as the old Nioh3Training_CcGet / _CcSet.
__declspec(dllexport) int Nioh3SoulCores_CcGet(void) { return CcGet(); }
__declspec(dllexport) int Nioh3SoulCores_CcSet(int on) { return CcSet(on); }

// soulcores.cpp DllMain: this file's copy of the mod_base statics (game base, folder, log).
void N3CcInit(void) {
    InitializeCriticalSection(&g_logcs);
    B = (uintptr_t)GetModuleHandleA(0);
    GetModuleFileNameA(0, g_dir, sizeof g_dir);
    { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
    GrInit(B, Log);
}
