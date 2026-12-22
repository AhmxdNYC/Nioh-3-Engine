// bossrush.cpp - Nioh3BossRush.dll: Boss Rush as its own mod (tools plan batch E; user rules 2, 12, 13). One translation unit.
// Every boss of a run is fought in one arena, back to back. What it needs from the game comes from the tools (bossrush_tools.h):
//   Trips (the arena trip, the in-place swap that brings each boss, the trip gate and label), Bosses (summon checks / plain summon,
//   boss-mode win and player-death counters), Combat (Rush modifiers, Ki bar tint), Menu & Overlay's overlay / menustate services (the HUD
//   card, the toast line, "a game menu hides overlays"). Boss Rush looks up no other mod (rule 13): with Training and Boss
// Rematch off or uninstalled it runs the same. The player's assists for the records come as Core ctx keys (shared/assist_ctx.h); its data
// (catalogue, arena table) ships beside its DLL. The one optional partner is the rule-4 combo: the Style Meter's service for the end
// card's style line. The tab: the Page Provider "page.BossRush" (bossrush_provider.h).
// Threads: one Boss Rush worker (~33 ms) runs the driver, the tab and every tool call; nothing runs on the game thread.
// Exports: Nioh3Mod_Init / Nioh3Mod_SetEnabled (Core). Service "bossrush" (shared/abi/bossrush_abi.h): the Style Meter's combo.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#include <atomic>
#include <set>
#include <string>
#include <vector>
#include <algorithm>
#include "../common/engine_paths.h"  // our own files: engine root / Mods folder in either layout
#include "../common/gamerva.h"
#include <intrin.h>
#include "../shared/code_ready.h"
#include "../shared/hookchain.h"
#define N3_LOG_NAME "Nioh3BossRush"  // its own log (Mods\BossRush\Nioh3BossRush.log)
#include "../common/mod_base.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
static int InSp(uint64_t) { return 0; }  // boss_hud_read.h's Picture Scroll hint: Boss Rush only reads the mission id
#include "../common/boss_hud_read.h"
#include "../common/dlc_read.h"
#include "../common/native_entry_gates_gen.h"
#include "../common/world_read.h"
#include "../shared/n3modules.h"
#include "../n3engine/src/core_api.h"
#include "../shared/start_line.h"
#include "../shared/abi/n3svc.h"
#include "../shared/abi/trips_abi.h"
#include "../common/gear_gate.h"
#include "../shared/abi/bosses_abi.h"
#include "../shared/abi/summon_abi.h"
#include "../shared/abi/combat_abi.h"
#include "../shared/abi/overlay_abi.h"
#include "../shared/abi/menustate_abi.h"
#include "../shared/abi/pages_abi.h"
#include "../shared/abi/bossrush_abi.h"
#include "../shared/abi/stylemeter_abi.h"
#include "../shared/assist_ctx.h"  // the player's assists as Core ctx keys (records)
#include "../common/boss_catalog_svc.h"
#include "../common/boss_rosters.h"
#include "../common/list_pick_calc.h"
#include "../menu_navigation.h"
#include "../shared/tsv_file.h"
#include "../shared/rush_ki_rgb.h"
#include "../shared/hud_place.h"
#include "../common/card_confirm.h"
#include "bossrush_calc.h"
#include "bossrush_fight_calc.h"
#include "bossrush_page_calc.h"
#include "../shared/n3abort.h"

namespace bossrush {
#include "bossrush_base.h"
#include "bossrush_tools.h"
#include "bossrush_state.h"
#include "bossrush_mods.h"
#include "bossrush_game.h"
#include "bossrush_records.h"
#include "bossrush_hud.h"
#include "bossrush_style.h"
#include "bossrush_driver.h"
#include "bossrush_page.h"
#include "menu/boss_rush_menu.h"
#include "bossrush_page_ui.h"
#include "bossrush_provider.h"

std::atomic<bool> g_offDone{false};  // the off steps ran for the current off period
// [Mods] BossRush turned off: the run ends, the modifiers go stock, the card hides, the tools are released, the tab goes away.
void TurnedOff() {
    if (g_rush.Active()) RushEnd(brush::kAborted, "Boss Rush turned off");
    RushModsSend(false, Ms());
    g_rushEndCard.open = false;
    g_rushSummaryUntil = 0;
    if (g_overlay && g_overlay->card) g_overlay->card(nullptr);
    RushHoldSet(0);
    if (g_summon && g_summon->despawn_owner) g_summon->despawn_owner("BossRush", 0);
    ToolsHold(false);
    Log("BossRush: turned off ([Mods] BossRush=0): run ended, modifiers stock, card hidden, tools released");
}
// [BossRush] MoveCancel -> Core ctx N3CTX_RUSH_MOVE_CANCEL (bossrush_abi.h; the Combat tool arms its decide-frame hook at stock when 1). Re-read every 2 s
// (an ini edit takes effect without a restart); [Mods] BossRush off publishes 0.
void MoveCancelPublish(ULONGLONG now) {
    static ULONGLONG last = 0;
    static int pub = -1;
    if (last && now - last < 2000) return;
    last = now;
    if (!NIOH3_CORE_HAS_V4(g_core) || !g_core->ctx_set) return;
    const int v = brush::MoveCancelPub(On(), IniInt(L"BossRush", L"MoveCancel", 1));
    if (v == pub) return;
    pub = v;
    g_core->ctx_set(N3CTX_RUSH_MOVE_CANCEL, v);
    Log("BossRush: move cancelling %s (ctx rush.move_cancel = %d; [BossRush] MoveCancel, [Mods] BossRush %s)", v ? "on" : "off", v, On() ? "on" : "off");
}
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
        Log("BossRush: code decrypted after %lu ms", ms);
    else
        Log("BossRush: code did not reach the expected state within %lu ms (%d of %d check spots found: %s) - starting anyway",
            ms, code.found, codeready::kSpotN, code.Why());
    GrVerify();
    RushCatalogueLoad();
    for (;;) {
        ToolsBind();
        ProviderPublish();
        MoveCancelPublish(Ms());
        if (On()) {
            g_offDone.store(false);
            RushArenaTick(Ms());
            RushTickImpl();
        } else if (!g_offDone.exchange(true)) {
            TurnedOff();
        }
        ProviderTick();
        if (g_pgWake) WaitForSingleObject(g_pgWake, 33);
        else Sleep(33);
    }
    return 0;
}
}  // namespace bossrush

// Style Meter's combo (rule 4): 1 while a Boss Rush run or its end card is up (it keeps its own result cards until ours is gone)
static int32_t RushResultHold(void) { return bossrush::g_rushCardHold.load(); }
static const N3BossRushSvc g_bossRushSvc = {N3_SVC_HDR(N3BossRushSvc, N3_BOSSRUSH_SVC_VERSION), &RushResultHold};

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    using namespace bossrush;
    g_core = api;
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "BossRush", Log);
    if (NIOH3_CORE_HAS_V3(api) && api->mod_flag) g_on = api->mod_flag("BossRush");
    Log("BossRush: Core v%u%s, [Mods] BossRush %s", api ? api->version : 0u, NIOH3_CORE_HAS_V4(api) ? " (tools)" : " (no tools: a run cannot start)", On() ? "on" : "off");
    if (NIOH3_CORE_HAS_V4(api) && !api->svc_publish(N3_BOSSRUSH_SVC, N3_BOSSRUSH_SVC_VERSION, &g_bossRushSvc, (uint32_t)sizeof g_bossRushSvc, "BossRush"))
        Log("BossRush: service \"%s\" refused (another owner holds the name): the Style Meter does not wait for the end card", N3_BOSSRUSH_SVC);
    return 7;
}
// Core's watcher thread after [Mods] BossRush flipped: the worker does the off steps (one thread owns the run)
extern "C" __declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    Log("BossRush: [Mods] BossRush -> %d", on);
    if (bossrush::g_pgWake) SetEvent(bossrush::g_pgWake);
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandleA(0);
        GetModuleFileNameA(h, g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        LogStart();
        Log("Nioh3BossRush loaded, base %p", (void*)B);
        GrInit(B, Log);  // PE header only; Grva() waits for the worker's GrVerify
        g_gr_mod = "BossRush";
        bossrush::BaseInitPaths(h);
        bossrush::g_pgWake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        HANDLE t = CreateThread(0, 0, bossrush::Worker, 0, 0, 0);
        if (t) CloseHandle(t);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
