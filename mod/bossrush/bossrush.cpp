// bossrush.cpp - Nioh3BossRush.dll: Boss Rush as its own mod (tools plan batch E; user rules 2, 12, 13). One translation unit.
// Every boss of a run is fought in one arena, back to back. What it needs from the game comes from the tools (bossrush_tools.h):
//   Trips (the arena trip, the in-place swap that brings each boss, the trip gate and label), Bosses (summon checks / plain summon,
//   boss-mode win and player-death counters), Combat (Rush modifiers, Ki bar tint), Menu & Overlay's overlay / menustate services (the HUD
//   card, the toast line, "a game menu hides overlays"). Boss Rush looks up no other mod (rule 13): with Training off or
// uninstalled it runs the same. The player's assists for the records come as Core ctx keys (shared/assist_ctx.h); its data
// (catalogue, arena table) ships beside its DLL. The optional partners are rule-4 combos: the Style Meter's service for the end
// card's style line, and the Weather mod's for "Random weather" (bossrush_weather.h).
// Two ways to play, one mod: "A run" (this file) and "One boss" (one/: the boss's own fight in his own arena, Boss Match until 2.0.28;
// host.h is all the two share). Pages: "page.BossRush.Home" (the tab: pick one, rush_home.h), "page.BossRush" (a run), "page.BossRush.Match" (one boss).
// The run itself is shared with Roguelike's boss run: common/boss_run (bossrush_ident.h says whose it is). No cards here: they are Roguelike's.
// Threads: one Boss Rush worker (~33 ms) runs the driver, the tab and every tool call.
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
#include "../common/code_wait.h"
#include <intrin.h>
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
#include "../shared/abi/gamestate_abi.h"
#include "../shared/abi/trips_abi.h"
#include "../common/gear_gate.h"
#include "../common/trips_state.h"
#include "../shared/abi/bosses_abi.h"
#include "../shared/abi/summon_abi.h"
#include "../shared/abi/combat_abi.h"
#include "../shared/abi/overlay_abi.h"
#include "../shared/abi/menustate_abi.h"
#include "../shared/abi/pages_abi.h"
#include "../shared/abi/bossrush_abi.h"
#include "../shared/abi/hudparts_abi.h"
#include "../common/session_hold.h"
#include "../shared/abi/stylemeter_abi.h"
#include "../shared/abi/weather_abi.h"
#include "../common/combo_bind.h"
#include "../shared/assist_ctx.h"  // the player's assists as Core ctx keys (records)
#include "../common/boss_catalog_svc.h"
#include "../common/boss_favs.h"
#include "../common/leave_row.h"
#include "../common/fight_options.h"
#include "../common/arena_points.h"
#include "../common/boss_rosters.h"
#include "../common/list_pick_calc.h"
#include "../menu_navigation.h"
#include "../shared/tsv_file.h"
#include "../shared/hud_place.h"
#include "../common/card_fight.h"
#include "../common/player_read_calc.h"
#include "bossrush_ident.h"
#include "../common/boss_run/bossrush_calc.h"
#include "../common/boss_run/bossrush_fight_calc.h"
#include "../common/boss_run/bossrush_page_calc.h"
#include "../common/boss_run/bossrush_style_calc.h"
#include "../common/boss_run/bossrush_weather_calc.h"
#include "../common/boss_run/bossrush_end_calc.h"
#include "../shared/n3abort.h"
#include "one/host.h"
#include "match_carry.h"
#include "one_boss_calc.h"
#include "../common/boss_run/saved_runs_calc.h"
#include "../common/codes_client.h"
#include "../common/page_kit.h"

namespace bossrush {
#include "../common/boss_run/bossrush_base.h"
#include "../common/boss_run/bossrush_tools.h"
#include "../common/boss_run/bossrush_state.h"
#include "../common/boss_run/bossrush_mods.h"
#include "../common/boss_run/bossrush_game.h"
#include "../common/boss_run/bossrush_records.h"
#include "../common/boss_run/bossrush_hud.h"
#include "../common/boss_run/bossrush_style.h"
#include "../common/boss_run/bossrush_nopicks.h"
#include "../common/boss_run/bossrush_gate.h"
#include "../common/boss_run/bossrush_driver.h"
#include "../common/boss_run/bossrush_weather.h"
#include "../common/boss_run/bossrush_page.h"
#include "../common/boss_run/menu/boss_rush_nopicks_menu.h"
#include "../common/boss_run/menu/boss_rush_menu.h"
#include "../common/boss_run/menu/boss_rush_saved_view.h"
#include "saved_menu.h"
#include "../common/boss_run/bossrush_reset.h"
#include "../common/boss_run/bossrush_page_ui.h"
#include "../common/boss_run/bossrush_provider.h"
#include "../common/boss_run/bossrush_pass.h"
#include "one_boss.h"
#include "reset_owner.h"
#include "home_page.h"

HMODULE g_self = nullptr;
// Once: the settings and data of the old Boss Match mod (match_carry.h). The mark is in our ini; without old files it is set too.
void MatchCarryOnce() {
    if (IniInt(L"BossRush", L"MatchMoved", 0)) return;
    wchar_t root[MAX_PATH] = L"";
    N3P_EngineExeW(root, MAX_PATH);
    if (wchar_t* s = wcsrchr(root, L'\\')) s[1] = 0;
    const matchcarry::Result r = matchcarry::Run(g_wdir, root, IniPath());
    if (r.found) Log("BossRush: Boss Match's settings %s: %d values, %d data files from %ls, %d old files kept in \"Old Boss Match\"", r.done ? "are here now" : "not all moved, again at the next start",
                     r.keys, r.files, r.from.c_str(), r.kept);
    if (r.done) WritePrivateProfileStringW(L"BossRush", L"MatchMoved", L"1", IniPath());
}
// one tab for the session: the table stays valid; an off mod answers UNAVAILABLE (the host checks the flag too)
const N3PageProvider g_pageProvider = {N3_SVC_HDR(N3PageProvider, N3PAGES_VERSION), "BossRush", "Boss Rush",
                                       N3PG_CAP_SNAPSHOT | N3PG_CAP_INPUT | N3PG_CAP_EXCLUSIVE, 0u,
                                       &PgAttach, &PgDetach, &PgPost, &PgCopy, nullptr, nullptr};  // no cross-tab jump: Boss Rush links to no other mod
bool g_pgPublished = false;
void ProviderPublish() {
    if (g_pgPublished || !NIOH3_CORE_HAS_V4(g_core)) return;
    g_pgPublished = g_core->svc_publish("page.BossRush", N3PAGES_VERSION, &g_pageProvider, sizeof g_pageProvider, "BossRush") != 0;
    Log("BossRush: tab provider page.BossRush %s", g_pgPublished ? "published" : "REFUSED");
}
const char* RushHostWhy() { return nullptr; }
bool RushPracticeOn() {
    const auto* gs = (const N3GameStateApi*)N3SvcGet(g_core, N3_GAMESTATE_SVC, 3);
    int32_t mode = -1;
    return gs && N3_SVC_HAS(gs, N3GameStateApi, session_get) && gs->session_get && gs->session_get(&mode, nullptr) && mode == 2;
}
// the two combos: the names as in the manifests (Weather: ours, Style Meter: its own)
bool RushStyleIsOn(uint64_t now) { static N3ComboSlot slot; return N3ComboIsOn(&slot, g_core, "BossRush", "StyleMeter", now) != 0; }
bool RushWeatherIsOn(uint64_t now) { static N3ComboSlot slot; return N3ComboIsOn(&slot, g_core, "BossRush", "Weather", now) != 0; }
// Once: "Random weather" was in the lists file; it is the combo with Weather now (manifest.ini ForCombo=, the Mod Combos page) and in the ini
void RushSettingsRead() {
    if (g_rushCfg.oldWeather < 0) return;
    wchar_t there[8];  // the ini has it already: the Mod Combos page was first (the combo was switched off there)
    const bool has = GetPrivateProfileStringW(L"BossRush", L"RandomWeather", L"", there, 8, IniPath()) != 0;
    if (g_rushCfg.oldWeather && !has && !WritePrivateProfileStringW(L"BossRush", L"RandomWeather", L"1", IniPath())) { Log("BossRush: random weather not carried over (%lu), next time", GetLastError()); return; }
    Log("BossRush: random weather (%s) %s", g_rushCfg.oldWeather ? "on" : "off", has ? "is in the ini already" : "carried over to the ini");
    g_rushCfg.oldWeather = -1;
    RushSave();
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
    // the Steam wrapper unpacks the game's code after we load: an address looked up too early stays lost
    GrWaitCode("BossRush");
    GrVerify();
    MatchCarryOnce();
    RushPassInit();
    RushLoad();  // the first page shows its difficulty and HUD
    pk::Start(&home::kPages, g_core, Log);
    ResetStart();
    for (;;) {
        if (On() && g_core) addon::Boot(g_self);  // once; the mod may be switched on later in the session
        ProviderPublish();
        MoveCancelPublish(Ms());
        RushResetTick();
        RushPass();
        addon::RunTick(g_rush.Active());
        OneTick(Ms());
        RushWeatherTick(Ms());  // every pass, on or off: however a run ends, the weather goes back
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
    if (!N3CodesStart(&g_svCodes, api, &saved::kKind)) Log("BossRush: " N3_CODES_NONE);
    fightopt::code::Start(api);  // so that every page knows a code of the Fight options
    RushHudPart((const N3HudPartsApi*)N3SvcGet(api, N3_HUDPARTS_SVC, 1), N3HUD_P_RUSH, "Boss Rush HUD");
    if (NIOH3_CORE_HAS_V4(api) && !api->svc_publish(N3_BOSSRUSH_SVC, N3_BOSSRUSH_SVC_VERSION, &g_bossRushSvc, (uint32_t)sizeof g_bossRushSvc, "BossRush"))
        Log("BossRush: service \"%s\" refused (another owner holds the name): the Style Meter does not wait for the end card", N3_BOSSRUSH_SVC);
    return 7;
}
namespace addon {
const N3Reset* HostReset() { return bossrush::RushReset(); }
void HostLog(const char* fmt, ...) {
    char m[1024];
    va_list a;
    va_start(a, fmt);
    vsnprintf(m, sizeof m, fmt, a);
    va_end(a);
    ::Log("%s", m);
}
bool HostOn() { return bossrush::On(); }
int HostTierNow() { return bossrush::OneTier(); }
const char* HostTierName() { return brush::DiffName(bossrush::OneTier()); }
const char* HostTierWhy() { return bossrush::OneTierWhy(); }
const char* HostTierHelp() { return bossrush::RushFooterDiff(); }
const char* HostRhythmNote() { return rhythm::kNote; }
const char* HostRhythmHelp() { return bossrush::RushRhythmHelp(); }
void HostTierStep(int dir) { bossrush::OneTierStep(dir); }
}  // namespace addon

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
        bossrush::g_self = h;
        bossrush::g_pgWake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        HANDLE t = CreateThread(0, 0, bossrush::Worker, 0, 0, 0);
        if (t) CloseHandle(t);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
