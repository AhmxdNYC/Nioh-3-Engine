// Nioh3CombatFlow.dll - Combat Flow: one unified combat-action mod combining:
//   1. Attack Cancel (Dodge, Mist, Block + Pause Hotkey + cancel.asi conflict guard)
//   2. Extra Weapons (3rd weapon slot per style, Cycle 1-2-3 / Direct RB+Up, Flash Attack, + 3-Weapon Gameplay HUD)
//   3. Guardian Spirit Skill Tuning (detects all 56 spirit skills & live last hitbox; Wind-up speed before first hitbox,
//      overall speed, and after the last hit: faster, or ended by the attack's own way out)
//
// Settings: Nioh3CombatFlow.ini next to the DLL. The settings of the two old mods come in once, by the loader (n3engine/src/retired.h).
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
#include "../common/code_wait.h"
#include "../shared/hookchain.h"
#define N3_LOG_NAME "Nioh3CombatFlow"
#include "../common/mod_base.h"
#include "../common/addr_ahead.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../shared/pattern_skip.h"
#include "../shared/n3modules.h"
#include "../common/own_ini.h"
#include "../common/ini_watch.h"
#include "../common/input_link.h"
#include "../common/mod_tick.h"
#include "../shared/abi/overlay_abi.h"
#include "../shared/abi/trips_abi.h"
#include "../shared/start_line.h"
#include "../shared/n3abort.h"
#include "../shared/abi/hudparts_abi.h"

#define CF_MOD "CombatFlow"

#include "extra_weapons_calc.h"
#include "ew_hud_calc.h"

// Extra Weapons helpers expected by extra_weapons_game.h
static int GateMenuOpen(void) { return MtMenuOpen(); }
static volatile LONG g_ew_kgwait = 1;
static int EwModTripWait(void) {
    if (!g_ew_kgwait || !g_mt_core || !g_mt_core->ctx_get) return 0;
    return EwTripWaits(g_mt_core->ctx_get(N3CTX_TRIP_KEEPGEAR, 0));
}
static uint32_t IhReadAction(uint64_t ctrl) { return ((uint32_t (*)(uint64_t))GrFn(0x358528))(ctrl); }
static void DrForceNative(uint64_t ctrl, uint32_t id) { ((void (*)(uint64_t, uint64_t, uint64_t, float))GrFn(0x66C4A8))(ctrl, (uint64_t)id, 0, 0.0f); }

static volatile LONG g_ew_on;
#include "ew_hud.h"
#include "extra_weapons_game.h"
#include "cn_game.h"
#include "gs_game.h"
#include "cf_pages.h"

static char g_cf_ini[MAX_PATH];
static volatile LONG g_ew_ini_on, g_ew_ini_ctrl, g_ew_ini_kgw = 1, g_ew_ini_fla = 1;
static volatile LONG g_ew_ini_hud = 1, g_ew_ini_hudStyle = EWH_STYLE_DIAMONDS, g_ew_ini_hudPos = EWH_POS_BR;

static void CfIniRead(const char* ini) {
    // [Cancel]
    const LONG cm = (LONG)CnMask(GetPrivateProfileIntA("Cancel", "Dodge", 1, ini) != 0,
                                 GetPrivateProfileIntA("Cancel", "Mist", 1, ini) != 0,
                                 GetPrivateProfileIntA("Cancel", "Block", 0, ini) != 0);
    InterlockedExchange(&g_cn_mask, cm);

    // [ExtraWeapons]
    InterlockedExchange(&g_ew_ini_on, GetPrivateProfileIntA("ExtraWeapons", "Enabled", 0, ini) ? 1 : 0);
    InterlockedExchange(&g_ew_ini_ctrl, GetPrivateProfileIntA("ExtraWeapons", "Control", 0, ini) == 1 ? 1 : 0);
    InterlockedExchange(&g_ew_ini_kgw, GetPrivateProfileIntA("ExtraWeapons", "WaitInModTrips", 1, ini) ? 1 : 0);
    InterlockedExchange(&g_ew_ini_fla, GetPrivateProfileIntA("ExtraWeapons", "DirectFlash", 1, ini) ? 1 : 0);
    InterlockedExchange(&g_ew_ini_hud, GetPrivateProfileIntA("ExtraWeapons", "HudOverlay", 1, ini) ? 1 : 0);
    const int hs = (int)GetPrivateProfileIntA("ExtraWeapons", "HudStyle", EWH_STYLE_DIAMONDS, ini);
    InterlockedExchange(&g_ew_ini_hudStyle, hs >= 0 && hs < EWH_STYLE_N ? hs : EWH_STYLE_DIAMONDS);
    const int hp = (int)GetPrivateProfileIntA("ExtraWeapons", "HudCorner", EWH_POS_BR, ini);
    InterlockedExchange(&g_ew_ini_hudPos, hp >= 0 && hp < EWH_POS_N ? hp : EWH_POS_BR);

    // [GuardianSpirit]
    GsCfg gc;
    gc.overallSpeed = (int)GetPrivateProfileIntA("GuardianSpirit", "OverallSpeed", 100, ini);
    gc.windupSpeed = (int)GetPrivateProfileIntA("GuardianSpirit", "WindupSpeed", 100, ini);
    gc.afterMode = (int)GetPrivateProfileIntA("GuardianSpirit", "AfterLastHit", GS_AFTER_OFF, ini);
    gc.afterSpeed = (int)GetPrivateProfileIntA("GuardianSpirit", "AfterHitSpeed", 250, ini);
    gc.includeSummon = GetPrivateProfileIntA("GuardianSpirit", "IncludeSummon", 1, ini) ? 1 : 0;
    gc = GsSanitize(gc);
    InterlockedExchange(&g_gs_cfgOverall, gc.overallSpeed);
    InterlockedExchange(&g_gs_cfgWindup, gc.windupSpeed);
    InterlockedExchange(&g_gs_cfgAfterMode, gc.afterMode);
    InterlockedExchange(&g_gs_cfgAfterSpeed, gc.afterSpeed);
    InterlockedExchange(&g_gs_cfgSummon, gc.includeSummon);
}

static IniWatch g_cf_w = {.read = CfIniRead, .every = 250};
static void CfWork(void) { IniWatchPoll(&g_cf_w); }

static DWORD WINAPI CfWorker(LPVOID p) {
    (void)p;
    GrWaitCode(CF_MOD);
    GrVerify();
    if (GetModuleHandleW(L"cancel.asi")) InterlockedExchange(&g_cn_module, 1);

    const char* bad = "";
    const int cnOk = CnFind(&bad);
    if (cnOk) Log("CANCEL: found key scan +%llX, controller table +%llX",
                  (unsigned long long)((uintptr_t)g_cn_scan - B), (unsigned long long)((uintptr_t)g_cn_table - B));
    else { Log("CANCEL: not found on this game version: %s", bad); PSkip_Off(CF_MOD, bad, "Cancel"); }
    InterlockedExchange(&g_cn_places, cnOk ? 1 : -1);

    int n[ANS_N] = {0};
    AoOffs o;
    const int gsOk = AoFindOffsets(&o, n);
    if (gsOk) g_gs_offs = o;
    InterlockedExchange(&g_gs_offsState, gsOk ? 1 : -1);
    Log("GUARDIAN SPIRIT: skill offsets %s (%d %d)", gsOk ? "ready" : "not found on this game version", n[ANS_SKILL], n[ANS_ROWID]);
    return 0;
}

static void CfStatusRead(int* cnState, int* gs, char* last, int cap) {  // menu thread
    const GsCfg c = GsCfgNow();
    *cnState = (int)g_cn_state;
    *gs = !GsAnyActive(&c) ? GSS_OFF : g_gs_offsState < 0 ? GSS_NOPLACE : g_gs_combatState < 0 ? GSS_NOTOOL : !g_gs_offsState ? GSS_WAIT : GSS_ON;
    const int d = (int)g_gs_lastDid;
    if (*gs != GSS_ON || !g_gs_lastWord) { last[0] = 0; return; }
    const AoSkillName* sn = AoSkill((uint32_t)g_gs_lastWord);
    snprintf(last, (size_t)cap, "%s%s", sn ? sn->name : "Guardian Spirit attack", d == 1 ? ", faster after the last hit" : d == 2 ? ", ended after the last hit" : "");
}


static void CfTick(void* ctx) {
    (void)ctx;
    static LONG iniOn, seen; static int modWas = 1;
    LogAlsoHere();
    if (IniWatchNew(&g_cf_w, &seen)) {
        const LONG on = g_ew_ini_on, ctrl = g_ew_ini_ctrl, kgw = g_ew_ini_kgw, fla = g_ew_ini_fla;
        const LONG hud = g_ew_ini_hud, hst = g_ew_ini_hudStyle, hpos = g_ew_ini_hudPos;
        if (kgw != g_ew_kgwait) InterlockedExchange(&g_ew_kgwait, kgw);
        if (fla != g_ew_flOn) InterlockedExchange(&g_ew_flOn, fla);
        if (hud != g_ewh_on) InterlockedExchange(&g_ewh_on, hud);
        if (hst != g_ewh_style) InterlockedExchange(&g_ewh_style, hst);
        if (hpos != g_ewh_pos) InterlockedExchange(&g_ewh_pos, hpos);
        if (on != iniOn) { iniOn = on; if (MtModOn()) InterlockedExchange(&g_ew_on, on); }
        if (ctrl != g_ew_ctrl) InterlockedExchange(&g_ew_ctrl, ctrl);
    }
    const int modOn = MtModOn();
    if (modOn != modWas) {
        modWas = modOn;
        iniOn = g_ew_ini_on;
        InterlockedExchange(&g_ew_on, modOn ? iniOn : 0);
        Log("COMBAT FLOW: %s on the Mods page", modOn ? "turned on" : "turned off");
    }

    const DWORD now = GetTickCount();
    const uint64_t me = (g_cn_places == 1 || g_gs_offsState == 1) ? PlayerChar() : 0;

    // 1. Attack Cancel
    CnTick(me, now, CF_MOD);

    // 2. Guardian Spirit Skill Speed & Last-Hitbox Finish
    if (modOn) GsTick(me, now, CF_MOD);
    else if (g_gs_speedGate) GsReset();

    // 3. Extra Weapons (+ Gameplay 3-Weapon HUD)
    EwHudRun();
    if (g_ew_status >= 0) {
        __try { EwTick(); }
        __except (EXCEPTION_EXECUTE_HANDLER) {
            Log("EXTRA WEAPONS tick exception %08lX - off for this session", GetExceptionCode());
            InterlockedExchange(&g_ew_status, -1);
            EwHudClear();
        }
    }
}

__declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    N3_START_LOG(Log, api);
    N3Abort_Install(api, CF_MOD, Log);
    GrAheadStart(CF_MOD);
    OwnIniPath((const void*)&CfTick, "Nioh3CombatFlow.ini", g_cf_ini);
    EwLoadIni(g_cf_ini);
    CfIniRead(g_cf_ini);
    g_ew_kgwait = g_ew_ini_kgw;
    g_ew_flOn = g_ew_ini_fla;
    g_ewh_on = g_ew_ini_hud;
    g_ewh_style = g_ew_ini_hudStyle;
    g_ewh_pos = g_ew_ini_hudPos;
    IniWatchFile(&g_cf_w, g_cf_ini);
    LogAlso(CfWork);

    if (!MtStart(api, CF_MOD, 420, CfTick, 0)) return 7;
    if (!MtModOn()) InterlockedExchange(&g_ew_on, 0);

    const CfPagesData pd = {Nioh3Training_EwSnapshot, Nioh3Training_EwSetRing, Nioh3Training_EwName, CfStatusRead, Log};
    Log("COMBAT FLOW: page.CombatFlow %s", CfPagesPublish((const Nioh3CoreApi*)api, &pd) ? "published" : "not published");

    static const N3HudField kHud[] = {  // the menu's HUD layout; the same keys and limits as in manifest.ini
        {"Show weapon slots", "HudOverlay", N3HUD_ONOFF, 0, 1, 1, 0}, {"Look", "HudStyle", N3HUD_CHOICE, 0, 1, 0, "Diamonds\0List\0"},
        {"Place", "HudCorner", N3HUD_CHOICE, 0, 3, 0, "Bottom right\0Bottom left\0Top right\0Top left\0"}};
    if (!N3HudPartAdd((const N3HudPartsApi*)MtSvc(N3_HUDPARTS_SVC, 1), N3HUD_P_WEAPONS, "Weapon slots", g_cf_ini, "ExtraWeapons", kHud, 3))
        Log("HUD layout: the Menu tool is missing or older: the weapon slots are not in it");
    HANDLE t = CreateThread(0, 0, CfWorker, 0, 0, 0);
    if (t) CloseHandle(t);
    else {
        Log("COMBAT FLOW: could not start worker thread (error %lu)", GetLastError());
        InterlockedExchange(&g_cn_places, -1);
        InterlockedExchange(&g_gs_offsState, -1);
    }
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandleA(0);
        N3P_EngineExeA(g_dir, sizeof g_dir);  // LogIn=root
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        LogStart();
        GrInit(B, Log);
        g_gr_mod = CF_MOD;
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
