// Nioh3SoulCores.dll (TASK #195806; tools plan S25: the whole Soul Cores feature).
// C side (common/gamerva.h, mod_base.h): the soul core swap (equip a core, names, catalog), soul core damage (soul_damage_game.h).
// C++ side (shared/gamerva.h, own sites / rvas): the form hooks (forms.cpp, moved from Boss Rematch), the pipe commands
// (sc_commands.cpp), the "page.SoulCores" tab (sc_menu.cpp), the overlay (sc_overlay.cpp). Works with Boss Rematch and Training off.
// Tick: Core v4 tick_add runs the swap on the game thread (layout 2 always has Core v4). Soul Cores never reaches into Training:
// the table's Tick is a no-op (no outside pump), and swap lines go to Nioh3SoulCores.log.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#include <atomic>
#include "../common/gamerva.h"
#include "../shared/hookchain.h"
#define N3_LOG_NAME "Nioh3SoulCores"  // its own log, not the shared Nioh3Training.log name (2.0.28)
#include "../common/mod_base.h"
#include "../common/addr_ahead.h"
#include "../shared/sc_abi.h"
#include "../n3engine/src/core_api.h"  // before the services: tool_bind.h needs both
#include "../shared/abi/soulcores_abi.h"
#include "sc_menu.h"

static void (*const ScFileLog)(const char*, ...) = Log;

#define N3T_API static
#include "../common/game_read.h"
#include "../soul_cores/soul_core_swap_game.h"
#undef N3T_API

#include "../shared/soul_core_api.h"
#include "../shared/start_line.h"
#include "../shared/n3abort.h"
#include "soul_damage_game.h"
#include "second_press_glow.h"

// sc_base.cpp addon::Log writes here (one log file per DLL)
extern "C" void ScLogLine(const char* line) { ScFileLog("%s", line); }

// sc_menu.cpp: the swap entry points by their old Training export name (the tuning menu asks for them by name)
extern "C" void* ScSwapExport(const char* name) {
    static const struct { const char* n; void* f; } k[] = {
        {"SoulCoreState", (void*)Nioh3Training_SoulCoreState},
        {"SoulCoreEquip", (void*)Nioh3Training_SoulCoreEquip},
        {"SoulCoreEquipResult", (void*)Nioh3Training_SoulCoreEquipResult},
        {"SoulCoreCatalog", (void*)Nioh3Training_SoulCoreCatalog},
        {"SoulCoreEquipItem", (void*)Nioh3Training_SoulCoreEquipItem},
        {"SoulCoreEquipItemYang", (void*)Nioh3Training_SoulCoreEquipItemYang},
        {"SoulCoreName", (void*)Nioh3Training_SoulCoreName},
        {"SoulCoreNameCached", (void*)Nioh3Training_SoulCoreNameCached},
    };
    if (!name) return nullptr;
    for (const auto& e : k) if (!strcmp(e.n, name)) return e.f;
    return nullptr;
}

// Game thread. Core v4 tick only (gate = the SoulCores mod flag).
static volatile LONG g_self_tick;
static __attribute__((noinline)) void ScTickGuarded(void) {  // SEH: never inlined (zig clang)
    __try { ScwTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { ScFileLog("SOULCORE swap tick exception %08lX", GetExceptionCode()); InterlockedExchange(&g_scw_req, 0); }
}
extern "C" void ScFormTick(void);  // forms_steer.inc: tells the GameState tool that a form runs
static __attribute__((noinline)) void ScFormGuarded(void) {
    __try { ScFormTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { }
}
extern "C" const N3SoulCoresSvc* ScServiceTable(void);  // forms.cpp
static void ScCoreTick(void*) { ScTickGuarded(); ScFormGuarded(); ScdTick(); ScdSecond(); }
// Core v4: the tab, the swap tick, the form hooks. An older Core (not layout 2): forms + keys + overlay still run; no tab, no swap.
extern "C" void N3CcAhead(void);  // crouchcancel.c: the same for its own address table
extern "C" __declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    N3_START_LOG(ScFileLog, api);
    N3Abort_Install(api, "SoulCores", ScFileLog);
    GrAheadStart("SoulCores");  // no game code search on a game thread later
    N3CcAhead();
    const Nioh3CoreApi* core = (const Nioh3CoreApi*)api;
    addon::ScSetCore(core);
    if (NIOH3_CORE_HAS_V4(core)) {
        volatile long* gate = core->mod_flag ? core->mod_flag("SoulCores") : nullptr;
        g_scd_gate = gate;
        if (GrTickAdd(core->tick_add, 0, ScCoreTick, nullptr, gate, "SoulCores") > 0) InterlockedExchange(&g_self_tick, 1);
        else ScFileLog("tick: Core tick_add refused; equip core from the menu is off this session");
        if (GrTickAdd(core->tick_add, 10, ScCcTick, nullptr, gate, "SoulCores") <= 0) ScFileLog("tick: Core refused the crouch cancel tick (no Frames tool binding)");
        const N3SoulCoresSvc* svc = ScServiceTable();
        if (!core->svc_publish(N3_SOULCORES_SVC, N3_SOULCORES_SVC_VERSION, svc, (uint32_t)sizeof *svc, "SoulCores"))
            ScFileLog("service \"%s\" refused (another owner holds the name): no combos with the Style Meter and the camera", N3_SOULCORES_SVC);
    }
    const int tabs = addon::ScMenuStart(NIOH3_CORE_HAS_V4(core) ? core : nullptr);
    ScFileLog("Nioh3Mod_Init: Core v%u, %d tab(s), swap tick %s", core ? core->version : 0u, tabs, g_self_tick ? "Core" : "off");
    addon::ScOverlayStart();
    addon::ScFormsStart();
    return 7;
}

extern "C" void N3CcInit(void);  // crouchcancel.c (TASK #197465): the crouch cancel trainer's own mod_base copy

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandleA(0);
        N3P_EngineExeA(g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        LogStart();
        GrInit(B, ScFileLog);
        ScFileLog("Nioh3SoulCores loaded, base %p", (void*)B);
        N3CcInit();
        addon::ScBaseInit(h);  // paths, game image, the C++ Grva (own rvas.json)
        addon::ScIniInit();    // the shipped ini when there is none, then the shipped defaults
        ScdLoadIni(addon::IniPath());
        N3CcLoadIni(addon::IniPath());  // crouch cancel trainer settings ([CrouchCancel], Nioh3SoulCores.ini)
        addon::ScRemoteStart();  // its own dev pipe ([Remote] Pipe = 1, off by default)
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
