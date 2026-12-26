// Nioh3TokoyamiWatch.dll (TASK #197465, human #197461): the Dark Realm (Tokoyami) enter / exit log as its own mod.
// Moved from Training's training_field.h (TASK #154562, human #154549). LOG ONLY: reads two bytes, never writes game memory.
// RE notes and the pure step: tokoyami_watch_calc.h (tests/tokoyami_watch_test.c).
// Batch F (tools plan S23): no Training. Core v4 ticks it every frame (common/mod_tick.h), it reads its own settings, and the
// bosses it names are the ones on the game's boss HP bar (common/boss_hud_read.h KbCollectHud: HP / Ki, the bar's placement id).
// 2.0.28: a hidden Tool=1 tool (Mods\Tools\TokoyamiWatch, tools/README-tools.md), part of logging: always loaded, no Mods-page row,
// no Forge card, never tied to Training. Its one setting is [Summon] TokoyamiLog = 1 (default) in its own Nioh3TokoyamiWatch.ini next
// to the DLL, taken over once from Nioh3Training.ini (common/own_ini.h).
#define N3_TOKOYAMIWATCH_DLL
#define N3T_API static
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#include "../common/gamerva.h"
#include "../shared/hookchain.h"
#define N3_LOG_NAME "Nioh3TokoyamiWatch"  // its own log, not the shared Nioh3Training.log name (2.0.28)
#include "../common/mod_base.h"
#include "../common/addr_ahead.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../common/mod_tick.h"
#include "../common/own_ini.h"
#include "../common/ini_watch.h"  // the settings, read by the log thread
#include "tokoyami_watch_calc.h"
static int InSp(uint64_t a) { (void)a; return 0; }  // boss_hud_read.h: no spawns of our own
#include "../common/boss_hud_read.h"
#include "../shared/start_line.h"
#include "../shared/n3abort.h"

static int g_cfg_tklog = 1; static TkWatch g_tk; static volatile LONG g_tk_lines;
static char g_tk_ini[MAX_PATH];

static void TkLoadIni(const char* ini) {
    snprintf(g_tk_ini, sizeof g_tk_ini, "%s", ini);
    g_cfg_tklog = GetPrivateProfileIntA("Summon", "TokoyamiLog", 1, ini);
    Log("TokoyamiLog %d (#154562 Dark Realm enter/exit log, read only), settings %s", g_cfg_tklog, ini);
}
// "boss on the HP bar (placement X, HP a/b, Ki c/d); ..." or "none". Game thread, SEH reads only.
static void TkBossSummary(char* who, int cap) {
    uint64_t act[8]; uint32_t id[8] = {0};
    int len = 0, n = 0;
    snprintf(who, (size_t)cap, "none");
    __try { n = KbCollectHud(act, 8, id); } __except (EXCEPTION_EXECUTE_HANDLER) { n = 0; }
    for (int i = 0; i < n && len < cap - 96; ++i) {
        uint64_t h = 0, hc = 0, hm = 0; float kc = 0, km = 0;
        __try { if (Rd64(act[i] + 0x3A0, &h) && h) { Rd64(h + 0x58, &hc); Rd64(h + 0x50, &hm); kc = *(float*)(h + 0xAC); km = *(float*)(h + 0xB0); } }
        __except (EXCEPTION_EXECUTE_HANDLER) { }
        len += snprintf(who + len, (size_t)(cap - len), "%sboss on the HP bar (placement %X, HP %llu/%llu, Ki %.0f/%.0f)", i ? "; " : "", id[i],
                        (unsigned long long)hc, (unsigned long long)hm, kc, km);
    }
}
static __attribute__((noinline)) void TokoyamiTick(void) {
    if (!g_cfg_tklog) return;
    uint64_t mgr = 0; uint8_t in = 0, x0d = 0; uint16_t realm = 0; int ok = 0;
    if (Grva(0x45BC1A8)) __try { mgr = *(volatile uint64_t*)(B + Grva(0x45BC1A8)); if (mgr) { in = *(volatile uint8_t*)mgr; x0d = *(volatile uint8_t*)(mgr + 0x0D); realm = *(volatile uint16_t*)(mgr + 2); ok = 1; } }
        __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    const DWORD now = GetTickCount();
    const uint32_t tEnter = g_tk.tEnter;
    const int ev = TkStep(&g_tk, ok, mgr, in, x0d, now);
    if (ev == TK_NONE || InterlockedIncrement(&g_tk_lines) > 500) return;
    char who[400];
    TkBossSummary(who, (int)sizeof who);
    static const char* const kEv[] = {"", "first", "enter", "exit", "flag", "lost"};
    if (ev == TK_EXIT)
        Log("TOKOYAMI exit boss=%s after %lu ms (enter #%d, realm %u, byte0D %u)", who, (unsigned long)(now - tEnter), g_tk.nEnter, realm, x0d);
    else if (ev == TK_LOST)
        Log("TOKOYAMI lost: manager gone (map unload), boss=%s", who);
    else
        Log("TOKOYAMI %s boss=%s in %u realm %u byte0D %u (enter #%d, mgr %p)", kEv[ev], who, g_tk.in, realm, g_tk.x0d, g_tk.nEnter, (void*)mgr);
}

static void TkCoreTick(void* ctx);
// Its own Nioh3TokoyamiWatch.ini (beside the DLL).
static void TkOwnIni(char ini[MAX_PATH]) {
    OwnIniPath((const void*)&TkCoreTick, "Nioh3TokoyamiWatch.ini", ini);
}
// Core tick (game thread, every frame; always on: Tokoyami Watch is part of logging, not a mod with its own switch). Its ini is
// re-read when the file changed (an edit by hand applies live).
static volatile LONG g_tk_ini_log = 1;  // the file's value
static void TkIniRead(const char* ini) { InterlockedExchange(&g_tk_ini_log, GetPrivateProfileIntA("Summon", "TokoyamiLog", 1, ini)); }
static IniWatch g_tk_w = {.read = TkIniRead, .every = 1000};
static void TkWork(void) { IniWatchPoll(&g_tk_w); }  // the log thread (LogAlso)
static void TkCoreTick(void* ctx) {
    (void)ctx;
    static LONG seen;
    LogAlsoHere();
    if (IniWatchNew(&g_tk_w, &seen)) {
        const int on = (int)g_tk_ini_log;
        if (on != g_cfg_tklog) { g_cfg_tklog = on; Log("TokoyamiLog %d (ini changed)", on); }
    }
    TokoyamiTick();
}

__declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "TokoyamiWatch", Log);
    GrAheadStart("TokoyamiWatch");  // no game code search on a game thread later
    { char ini[MAX_PATH]; TkOwnIni(ini); TkLoadIni(ini); }
    IniWatchFile(&g_tk_w, g_tk_ini); LogAlso(TkWork);
    MtStart(api, "TokoyamiWatch", 400, TkCoreTick, 0);  // not gated: a tool, part of logging, always on (no [Mods] row, not tied to Training)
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
        g_gr_mod = "TokoyamiWatch";
        Log("Nioh3TokoyamiWatch loaded, base %p", (void*)B);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
