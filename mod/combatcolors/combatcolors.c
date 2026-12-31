// Nioh3CombatColors.dll - the player's own colours for combat effects: Arts Proficiency (effects, weapon glow, gauge and stance display),
// Ki Pulse, perfect Ki Pulse, shockwave, slash, after image. Moved out of Nioh3ArtsProficiency.dll on 12-23; neither mod needs the other.
// Core ticks it every frame (common/mod_tick.h). Until a colour or the log is on, the game's code is untouched. Settings: its own
// Nioh3CombatColors.ini next to the DLL ([KiColor], [KiPulse], [PerfectKiPulse], [Shockwave], [SlashSamurai], [SlashNinja]: ap_fx_game.h,
// ap_kp_color.h; [AfterImageSamurai], [AfterImageNinja]: cc_after_image.h; which mode: cc_mode.h;
// lasts, size, thickness: cc_look_game.h; martial arts: cc_martial.h; the Guardian Spirit attack: cc_spirit.h; talismans: cc_talisman.h; outlines: cc_outline.h, [Body] cc_body_outline.h).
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
#define N3_LOG_NAME "Nioh3CombatColors"
#include "../common/mod_base.h"
#include "../common/addr_ahead.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../common/own_ini.h"
#include "../common/mod_tick.h"
#include "../common/ap_status_read.h"
static int InSp(uint64_t a) { (void)a; return 0; }  // boss_hud_read.h: no spawns of our own
#include "../common/boss_hud_read.h"
#include "../shared/abi/combat_abi.h"  // the Combat tool draws our colour into the HUD (N3CB_WALK_HUD)
static char g_cc_ini[MAX_PATH];
#include "ap_fx_preview.h"
#include "ap_fx_game.h"
#include "cc_style_rank.h"  // the combo with Style Meter
#include "cc_codes_page.h"   // looks: saved, copied and pasted as a code
#include "../shared/start_line.h"
#include "../shared/n3abort.h"

static void CcTick(void* ctx) {  // game thread, every frame, also while the Mods page has the mod off: then what we changed goes back, once
    static int on; (void)ctx;
    if (!MtModOn()) { if (on) { on = 0; ApFxOff(); } else ApFxRest(); return; }
    on = 1;
    ApFxTick(GetTickCount());
}

__declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "CombatColors", Log);
    GrAheadStart("CombatColors");  // no game code search on a game thread later
    OwnIniPath((const void*)&CcTick, "Nioh3CombatColors.ini", g_cc_ini);
    g_rb_rank = CcStyleRank; g_rb_rgb = CcStyleRgb;
    if (NIOH3_CORE_HAS_V4((const Nioh3CoreApi*)api)) CcsStart((const Nioh3CoreApi*)api);
    MtStart(api, "CombatColors", 411, CcTick, 0);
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
        g_gr_mod = "CombatColors";
        Log("Nioh3CombatColors loaded, base %p", (void*)B);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
