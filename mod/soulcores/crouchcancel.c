// Crouch cancel trainer: wholly part of Nioh3SoulCores.dll (TASK #197465, human #197460; S25 user ruling: crouch cancel belongs to Soul
// Cores only, nothing of it is Training's). Body: crouch_cancel_game.h (panel + CcStep glue; pure part crouch_cancel.h, tests/crouch_cancel_test.c).
// Signal: the Frames tool (Nioh3Frames.dll, shared/abi/frames_abi.h) - this file binds it itself from the Core tick (ScCcTick, game
// thread), asks for the player row only while the trainer is on, and feeds CcStep from the tool's player row (action id, hit windows) on
// the tool's game clock (feed order 40). No Frames tool = no numbers (the row still switches; the log says why).
// Settings: Nioh3SoulCores.ini [CrouchCancel] On / X / Y / TimeoutMs and the ids ThrowIds / ContinueIds / CrouchIds / MaxMs (taken over
// once from Nioh3Training.ini by sc_base.cpp ScIniInit). The 'Crouch cancel' row of this DLL's Soul Cores tab calls Nioh3SoulCores_CcGet / _CcSet.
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
#define N3_LOG_NAME "Nioh3SoulCores"  // same file as soulcores.cpp: one log per DLL
#include "../common/mod_base.h"
#include "../common/addr_ahead.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../common/tool_bind.h"
#include "../common/frame_probe.h"
#include "../shared/abi/frames_abi.h"
#include "../shared/gdi_stroke_text.h"
#include "../common/panel_beside.h"
#include "../common/picture_geom.h"  // BnGeom: the 16:9 picture geometry and font size (shared)
#include "crouch_cancel.h"

#define N3_FRAMES_DLL "Nioh3Frames"
static volatile LONG g_cc_on;  // [CrouchCancel] On: the Frames feed gate and the panel
static SmTmtmCfg g_cc_ids;     // [CrouchCancel] ThrowIds / ContinueIds / CrouchIds / MaxMs (defaults: common/tmtm.h)
int ScOverlayHiddenAny(void);  // sc_overlay.cpp: overlays hide over a game menu or the mod menu
#include "crouch_cancel_game.h"

// [CrouchCancel] id lists: the style meter's crouch-cancel rule (common/tmtm.h), Soul Cores' own copy. Empty / bad = the defaults.
static void CcLoadIds(const char* ini) {
    char tb[160]; uint32_t ids[SM_TMTM_IDS]; int k;
    SmTmtmCfgDefaults(&g_cc_ids);
    GetPrivateProfileStringA("CrouchCancel", "ThrowIds", "", tb, sizeof tb, ini); SmTmtmAddThrows(&g_cc_ids, ids, SmTmtmParse(tb, ids));
    GetPrivateProfileStringA("CrouchCancel", "ContinueIds", "", tb, sizeof tb, ini); if ((k = SmTmtmParse(tb, ids)) > 0) { g_cc_ids.nCont = k; for (int i = 0; i < k; ++i) g_cc_ids.cont[i] = ids[i]; }
    GetPrivateProfileStringA("CrouchCancel", "CrouchIds", "", tb, sizeof tb, ini); if ((k = SmTmtmParse(tb, ids)) > 0) { g_cc_ids.nCrouch = k; for (int i = 0; i < k; ++i) g_cc_ids.crouch[i] = ids[i]; }
    g_cc_ids.maxMs = (int)GetPrivateProfileIntA("CrouchCancel", "MaxMs", SM_TMTM_MAX_MS, ini);
    if (g_cc_ids.maxMs < 17) g_cc_ids.maxMs = 17;
    if (g_cc_ids.maxMs > 500) g_cc_ids.maxMs = 500;
}

// ---- the Frames tool ----
static const N3FramesApi* g_cc_fr;
static void CcFramesFeed(void* ctx, double gdt) {  // game thread, the tool's lock held, after its bookkeeping
    (void)ctx; (void)gdt;
    if (!g_cc_on || !g_cc_fr) return;
    const FmSlot* pl = (const FmSlot*)g_cc_fr->fp + N3FR_PLAYER;
    const uint32_t act = pl->valid && pl->run.act != 0xFFFFFFFFu ? pl->run.act : 0;
    CcFeedIn(&g_cc_ids, *g_cc_fr->gms, act, pl->valid && pl->run.hits > 0);
}
static void CcFramesBind(void) {
    static DWORD last; static int said;
    const DWORD now = GetTickCount();
    if (g_cc_fr || now - last < 1000) return;
    last = now;
    const N3FramesApi* f = (const N3FramesApi*)N3ToolGet(N3_FRAMES_SVC, N3_FRAMES_VERSION, N3_FRAMES_DLL);
    if (!f) { if (!said++) Log("CROUCH CANCEL: no Frames tool yet (Mods\\Tools\\Frames); the trainer shows no numbers until it publishes"); return; }
    if (f->fp_stride != sizeof(FmSlot)) { if (said < 1000) { said = 1000; Log("CROUCH CANCEL: the Frames tool's probe layout differs (%u, needs %u): mixed install, no numbers", f->fp_stride, (unsigned)sizeof(FmSlot)); } return; }
    if (!f->feed_add || f->feed_add(40, CcFramesFeed, 0, (volatile long*)&g_cc_on, "SoulCores") <= 0) { if (said < 2000) { said = 2000; Log("CROUCH CANCEL: the Frames tool refused the feed"); } return; }
    g_cc_fr = f;
    Log("CROUCH CANCEL: bound the Frames tool (player row, game clock)");
}
// Core tick (soulcores.cpp, game thread, gate = the SoulCores mod flag): bind the tool, ask for the player row only while on.
void ScCcTick(void* ctx) {
    (void)ctx;
    if (!g_cc_on && !g_cc_fr) return;  // never asked for anything yet: nothing to bind
    CcFramesBind();
    if (!g_cc_fr || !g_cc_fr->need) return;
    static int had;
    const int want = g_cc_on ? 1 : 0;
    if (want != had) {
        had = want;
        g_cc_fr->need("SoulCores", want ? N3FR_NEED_PLAYER : 0);
        if (want) N3ToolAcquire(N3_FRAMES_SVC, "SoulCores", N3_FRAMES_DLL); else N3ToolRelease(N3_FRAMES_SVC, "SoulCores", N3_FRAMES_DLL);
    }
}

// Soul Cores tab row (page worker). Same contracts as the old Nioh3Training_CcGet / _CcSet.
__declspec(dllexport) int Nioh3SoulCores_CcGet(void) { return CcGet(); }
__declspec(dllexport) int Nioh3SoulCores_CcSet(int on) { return CcSet(on); }
// sc_menu.cpp overlay text (TASK #138303): 1 on a loading screen, the game state byte [2] the style meter and status 'loading=' read.
__attribute__((noinline)) int ScGameLoading(void) {
    const uint8_t* g = GameState();
    int v = 0;
    __try { v = g ? g[2] : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { v = 0; }
    return v != 0;
}

// soulcores.cpp DllMain: this file's copy of the mod_base statics (game base, folder, log).
void N3CcInit(void) {
    InitializeCriticalSection(&g_logcs);
    B = (uintptr_t)GetModuleHandleA(0);
    N3P_EngineExeA(g_dir, sizeof g_dir);
    { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
    GrInit(B, Log);
}
// soulcores.cpp Nioh3Mod_Init: this file's addresses, looked up before the first use (common/addr_ahead.h).
void N3CcAhead(void) { GrAheadStart("SoulCores crouch cancel"); }
// soulcores.cpp DllMain, after the ini is there: the trainer's settings from Nioh3SoulCores.ini.
void N3CcLoadIni(const wchar_t* iniW) {
    char ini[MAX_PATH * 2];
    if (!WideCharToMultiByte(CP_ACP, 0, iniW, -1, ini, sizeof ini, 0, 0)) return;
    CcLoadIds(ini);
    CcLoadIni(ini);
}
