// carnage.cpp - Nioh3Carnage.dll: "Carnage Select", Battlefield of Carnage floor / Depths layout / Commander start as its own mod
// (2.0.28 user ruling; user rules 2, 3, 5, 12, 13). One translation unit. Original feature: Zack7214 (a62fc58e9 / 285313c8b), first in
// Boss Rematch, then on Training's Player tab; moved here unchanged in behaviour (fail-closed DLC2 gate, byte patterns only).
// Needs no other mod: its game reads come from mod/common (gamerva / dlc_read / scene_read / game_readers), its game-thread call
// from Core v4's tick (common/mod_tick.h), its tab from the Page Provider runtime (common/page_kit.h, "page.Carnage"). Training's
// session state is read as Core ctx keys (shared/session_ctx.h); Training and Boss Rematch may be on, off or uninstalled.
// Threads: DllMain starts one worker (waits for the decrypted code, resolves the game addresses, then publishes the tab); page_kit's
// UI worker runs the rows; the Core tick runs the start on the game thread.
// Exports: Nioh3Mod_Init / Nioh3Mod_SetEnabled (Core).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#include <atomic>
#include "../common/gamerva.h"
#include <intrin.h>
#include "../shared/code_ready.h"
#include "../shared/hookchain.h"  // mod_base.h's hook helpers need it (this mod hooks nothing)
#define N3_LOG_NAME "Nioh3Carnage"  // its own log (Mods\Carnage\Nioh3Carnage.log)
#include "../common/mod_base.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../common/dlc_read.h"
#include "../common/scene_read.h"
#include "../common/mod_tick.h"
#include "../common/page_kit.h"
#include "../shared/abi/n3svc.h"
#include "../shared/abi/overlay_abi.h"
#include "../shared/session_ctx.h"
#include "../shared/start_line.h"
#include "../shared/n3abort.h"
#include "carnage_calc.h"

#define CARNAGE_VERSION "1.0.0"

namespace carnage {
constexpr uint32_t cWhite = 0xFFFFFF, cGray = 0xB4B4B4, cDim = 0x7A7A7A, cGreen = 0x6CFF6C, cOrange = 0x3C8CFF;  // 0xBBGGRR
#include "carnage_read.h"
#include "carnage_game.h"
#include "carnage_page.h"

DWORD WINAPI Worker(LPVOID) {
    // the Steam wrapper unpacks the game's code after we load: wait until all of it is there, an address missed now stays lost
    const DWORD t0 = GetTickCount();
    const codeready::Result code = codeready::Wait(
        [](const char* s) {
            GrPat p;
            const uint8_t* hit = nullptr;
            return GrParse(s, &p) && GrScan(&p, &hit) == 1;
        },
        [] { return (uint32_t)GetTickCount(); }, [](uint32_t ms) { Sleep(ms); });
    const unsigned long ms = GetTickCount() - t0;
    if (code.All())
        Log("Carnage: code decrypted after %lu ms", ms);
    else
        Log("Carnage: code did not reach the expected state within %lu ms (%d of %d check spots found: %s) - starting anyway",
            ms, code.found, codeready::kSpotN, code.Why());
    g_codeWhy = code.Why();
    GrVerify();
    g_grReady.store(true);
    PicksLoad();
    // Core.dll comes up with Nioh3Engine.asi: wait for its v4 table (up to 5 min), then publish the tab
    for (int i = 0; i < 1500 && !pk::detail::CoreTable(); ++i) Sleep(200);
    const int n = pk::Start(&kPages, nullptr, Log);
    Log("Carnage: tab %s", n ? "published (page.Carnage)" : "not published (no Core v4): the mod has no tab this session");
    return 0;
}
}  // namespace carnage

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "Carnage", Log);
    const int t = MtStart(api, "Carnage", 400, carnage::CarnageTick, 1);  // gated: Core skips the tick while [Mods] Carnage is off
    Log("Carnage: Core v%u, [Mods] Carnage %s, game tick %s", api ? api->version : 0u, MtModOn() ? "on" : "off", t ? "added" : "not added");
    return 7;
}
// Core's watcher thread after [Mods] Carnage flipped. Off: a pick still waiting is dropped (page_kit closes the tab by itself).
extern "C" __declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    if (!on && carnage::g_cwPend.exchange(0)) Log("Carnage: turned off: the waiting start was dropped");
    Log("Carnage: [Mods] Carnage -> %d", on);
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandleA(0);
        GetModuleFileNameA(h, g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        LogStart();
        Log("Nioh3Carnage loaded, base %p", (void*)B);
        GrInit(B, Log);  // PE header only; the worker waits for the decrypted code before any Grva / scan
        g_gr_mod = "Carnage";
        HANDLE t = CreateThread(0, 0, carnage::Worker, 0, 0, 0);
        if (t) CloseHandle(t);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
