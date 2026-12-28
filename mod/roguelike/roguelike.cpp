// roguelike.cpp - Nioh3Roguelike.dll: the Roguelike mode. Two ways to play: the full run (endless, a new character, until he dies: rl_driver.h) and the boss run (the
// player's own character, a card after each boss: rl_boss.h). One tab for both (rl_play.h), one worker, and never both at once. One translation unit.
// The run loop is rl_driver.h; what the player sees: the tab (rl_page.h), the choice pictures (common/run_cards_draw.h), the HUD and the end card (rl_hud.h). His settings:
// rl_config.h, the best runs: rl_records.h. Needs no other mod; what it does in the game comes from the tools.
// Tests in the game use Nioh3Roguelike.ini beside the DLL (looked at every second, only a CHANGED Go= does something, so nothing starts by itself):
//   [Test] Go=1  Do=start  Class=0  Samurai=0  Ninja=0  Code=4711  Tier=0      a run (Class 0 Samurai, 1 Ninja, 2 Onmyo Mage, 3 My build; weapon -1 = asked in the arena)
//   [Test] Go=2  Do=take   Take=0                                              the first place of the choice that waits
//   [Test] Go=3  Do=leave                                                      out, through the title
// Threads: the worker (~33 ms) decides everything and talks to the tools; the game thread runs the kit and the rules of the hits (rl_driver.h, rl_fx.h).
// Exports: Nioh3Mod_Init / Nioh3Mod_SetEnabled (Core).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <atomic>
#include <set>
#include <string>
#include <vector>
#include "../common/engine_paths.h"
#include "../common/gamerva.h"
#include "../common/code_wait.h"
#include <intrin.h>
#include "../shared/hookchain.h"
#define N3_LOG_NAME "Nioh3Roguelike"
#include "../common/mod_base.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
static int InSp(uint64_t) { return 0; }
#include "../common/boss_hud_read.h"
#include "../common/native_entry_gates_gen.h"
#include "../common/boss_spawn.h"
#include "../common/world_read.h"
#include "../n3engine/src/core_api.h"
#include "../shared/abi/n3svc.h"
#include "../shared/abi/trips_abi.h"
#include "../shared/abi/bosses_abi.h"
#include "../shared/abi/summon_abi.h"
#include "../shared/abi/combat_abi.h"
#include "../shared/abi/runmind_abi.h"
#include "../shared/abi/overlay_abi.h"
#include "../shared/abi/menustate_abi.h"
#include "../shared/page_kit.h"
#include "../shared/hud_place.h"
#include "../shared/tsv_file.h"
#include "../shared/n3abort.h"
#include "../shared/start_line.h"
#include "../common/dlc_read.h"
#include "../common/boss_catalog.h"
#include "../common/boss_catalog_svc.h"
#include "../common/card_fight.h"
#include "../common/scene_read.h"
#include "../common/player_read_calc.h"
#include "../common/arts_gauge.h"
#include "../common/player_style.h"
#include "../common/move_names/an_name_calc.h"
#include "../common/move_names/an_read.h"
#define CT_HAND_PLAYER PlayerChar
#include "../common/weapon_hand.h"
#include "../common/dodge_row.h"
#include "../common/seal_acts.h"  // global: run_cards_build.h is used in two namespaces here
#include "../common/run_cards_draw.h"
#include "../common/run_watch_calc.h"
#include "../common/assist_read.h"
#include "rl_driver_calc.h"
#include "rl_records_calc.h"
#include "rl_mind_calc.h"
#include "rl_drops_calc.h"
#include "../common/combo_bind.h"
#include "rl_show_draw.h"
#include "rl_moves_draw.h"
#include "rl_learn_show_calc.h"
#if __has_include("rl_kit_game.h")
#include "rl_kit_game.h"
#include "rl_moves_game.h"
#endif

namespace roguelike {
constexpr uint32_t cGreen = 0x6CFF6C, cYellow = 0x40E6FF, cOrange = 0x3C8CFF;  // 0xBBGGRR
const Nioh3CoreApi* g_core = nullptr;
volatile long* g_on = nullptr;  // [Mods] Roguelike; nullptr = on
const N3TripsApi* g_trips = nullptr; const N3SummonApi* g_summon = nullptr; const N3BossesApi* g_bosses = nullptr;
const N3CombatApi* g_combat = nullptr; const N3OverlayApi* g_overlay = nullptr; const N3MenuStateApi* g_menuState = nullptr;
ULONGLONG Ms() { return GetTickCount64(); }
bool On() { return !g_on || *g_on != 0; }
void ToastF(uint32_t color, ULONGLONG ms, const char* fmt, ...) {
    char b[160]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    Log("Roguelike: toast: %s", b);
    if (N3_SVC_HAS(g_overlay, N3OverlayApi, toast) && g_overlay->toast) g_overlay->toast(b, color, (int)ms);
}
#define RUN_CARDS_OWNER "Roguelike"
#define RUN_CARDS_TITLE "Roguelike"
#define RUN_CARDS_LAYER N3OV_LAYER_ROGUE  // its own; an older overlay refuses it: then no picture shows and a choice is taken on the page
#include "../common/run_cards_build.h"
#include "../common/run_cards_game.h"
#include "rl_driver.h"
#include "rl_ports_game.h"
#include "rl_config.h"
#include "rl_records.h"
#include "rl_meta.h"
static bool RlMindIsOn(uint64_t now) { static N3ComboSlot slot; return N3ComboIsOn(&slot, g_core, "Roguelike", "EnemyAI", now) != 0; }  // the combo on the Mod Combos page
#include "rl_mind.h"
#include "rl_drops.h"
#include "rl_hud.h"
#include "rl_moves_hud.h"
#include "rl_page.h"
#include "rl_play.h"
}  // namespace roguelike
#include "rl_boss.h"
#include "../common/codes_client.h"
#include "rl_share_calc.h"
#include "rl_share.h"
static const N3HudField k_hud[] = {  // the menu's HUD layout; as rl_config.h
    {"HUD in a fight", "Hud", N3HUD_ONOFF, 0, 1, 1, nullptr}, {"Left-right", "HudX", N3HUD_PLACE, 0, 1000, 990, nullptr}, {"Up-down", "HudY", N3HUD_PLACE, 0, 1000, 200, nullptr}, {"Size", "HudScale", N3HUD_PERCENT, 50, 200, 100, nullptr},
    {"Moves", "Moves", N3HUD_ONOFF, 0, 1, 1, nullptr}, {"Moves left-right", "MovesX", N3HUD_PLACE, 0, 1000, 14, nullptr}, {"Moves up-down", "MovesY", N3HUD_PLACE, 0, 1000, 580, nullptr}, {"Moves size", "MovesScale", N3HUD_PERCENT, 50, 200, 100, nullptr}, {"Moves look", "MovesLook", N3HUD_CHOICE, 0, 2, 0, "Text only\0Dark box\0One line\0"}};

namespace roguelike {
// "Reset to defaults" (shared/abi/reset_abi.h): what the player set for the full run (rl_config.h) and for the boss run
int32_t RlDiffer(int32_t page) { return page && page != kPgHud ? bossrush::RushPageDiffer(page) : RlCfgDiffer(page != 0) + (page ? 0 : bossrush::RushDiffer()); }
int32_t RlReset(int32_t page) {
    if (page && page != kPgHud) return bossrush::RushPageReset(page);
    RlCfgReset(page != 0);
    if (!page) { bossrush::g_rushResetAsk = true; bossrush::PgWake(); }
    return 0;
}
const char* RlResetBusy() { return RlBusy(RlLook().state) || bossrush::g_rush.Active() ? "Not now: a run is on. Reset after it ends." : nullptr; }
constexpr N3ResetOwner kResetOwner = {sizeof kResetOwner, 0, "Roguelike", "Roguelike", "Your run code, records, upgrade points, upgrades and the Fight options stay.", RlDiffer, RlReset, RlResetBusy};

void PageOpen() {
    g_plBoss = RlSide{bossrush::PgAttach, bossrush::PgDetach, bossrush::PgPost, bossrush::PgCopy, bossrush::PgLines, bossrush::PlayFlip};
    g_rlp = RlPageData{RlLook, RlLookBuild, RlRecCopy, RlCfgGet, RlCfgSet, [](const RlCfg& c) { RlAskStart(c.code, RlCfgCls(c), RlCfgArm(c, 0), RlCfgArm(c, 1), c.tier); }, [](bool on, const RlCfg& c) { RlAskAgain(on, c.code, RlCfgCls(c), RlCfgArm(c, 0), RlCfgArm(c, 1), c.tier); },
                       RlAskTake, RlAskLeave, RunCardsNewCode, nullptr, nullptr, RlMetaCopy, RlMetaBuy, RlMetaRefund};
    RlShareStart();
    n3pk_init(&g_rlPageKit, &kRlPageDef);
    static N3Reset fight;
    if (!N3ResetStart(&g_rlPageKit.reset, g_core, &kResetOwner)) Log("Roguelike: " N3_RESET_NONE);
    N3ResetStart(&fight, g_core, &fightopt::kOwner<bossrush::RushFightSet>);
    if (NIOH3_CORE_HAS_V4(g_core)) g_core->svc_publish("page.Roguelike", N3PAGES_VERSION, &kRlPlay, (uint32_t)sizeof kRlPlay, "Roguelike");
}

void ToolsBind() {  // the tools publish during their own start: looked for every 2 s until they are there. One not there after 10 s is named once
    static ULONGLONG next = 0, first = 0; const ULONGLONG now = Ms();
    if (now < next) return;
    next = now + 2000;
    if (!first) first = now;
    struct Want { const char* name; const void** slot; const char *tool, *lost; };
    const Want w[] = {{N3_TRIPS_SVC, (const void**)&g_trips, "Trips", "no run can start"},
                      {N3_SUMMON_SVC, (const void**)&g_summon, "Bosses", "no boss can be called, so no run can start"},
                      {N3_BOSSES_SVC, (const void**)&g_bosses, "Bosses", "the rooms have no enemies, so no run can start"},
                      {N3_COMBAT_SVC, (const void**)&g_combat, "Combat", "rooms, cards and difficulty cannot be set, so no run can start"},
                      {N3_RUNMIND_SVC, (const void**)&g_mind, "Combat", "the enemies of a run fight as the game made them"},
                      {N3_OVERLAY_SVC, (const void**)&g_overlay, "Menu", "no display in a fight and no messages"},
                      {N3_MENUSTATE_SVC, (const void**)&g_menuState, "Menu", "an open menu is not noticed"}};
    static bool told[sizeof w / sizeof *w];
    for (size_t i = 0; i < sizeof w / sizeof *w; ++i) {
        const Want& x = w[i];
        if (*x.slot) continue;
        if (const void* t = N3SvcGet(g_core, x.name, 1)) { *x.slot = t; Log("Roguelike: service '%s' v%u found", x.name, ((const N3SvcHeader*)t)->version); }
        else if (!told[i] && now - first >= 10000) { told[i] = true; Log("Roguelike: service '%s' is missing (tool %s off, missing or old): %s", x.name, x.tool, x.lost); }
    }
}
void TestSwitch() {  // see the top of this file
    static ULONGLONG next = 0; static int seen = -1; const ULONGLONG now = Ms();
    if (now < next) return;
    next = now + 1000;
    char ini[MAX_PATH], what[16]; snprintf(ini, sizeof ini, "%s\\Nioh3Roguelike.ini", g_dir);
    const auto num = [&](const char* k, int def) { return (int)GetPrivateProfileIntA("Test", k, def, ini); };
    const int go = num("Go", 0), was = seen;
    seen = go;
    if (was < 0 || go == was) return;
    GetPrivateProfileStringA("Test", "Do", "", what, sizeof what, ini);
    Log("Roguelike: test switch %d: %s (state %d)", go, what, RlLook().state);
    if (!strcmp(what, "start")) RlAskStart(num("Code", 0), num("Class", 0), num("Samurai", 0), num("Ninja", 0), num("Tier", 0));
    if (!strcmp(what, "take")) RlAskTake(num("Take", 0));
    if (!strcmp(what, "leave")) RlAskLeave();
}
DWORD WINAPI Worker(LPVOID) {
    GrWaitCode("Roguelike");  // the Steam wrapper unpacks the game's code after we load
    GrVerify();
    RlRecLoad();
    RlMetaLoad();
    bossrush::RushPassInit();
    for (;;) {
        RlCfgTick(Ms()); ToolsBind(); TestSwitch(); RlTick(Ms()); RlMindTick(Ms()); RlDropsTick(bossrush::g_rush.Active() && !(N3_SVC_HAS(g_bosses, N3BossesApi, rule) && g_bosses->rule(N3_BR_LOOT) > 0)); RlRecTick(); RlMetaTick(); RlHudTick(Ms()); RlMovesTick(Ms()); RlShareTick();
        bossrush::RushResetTick();
        bossrush::RushPass();
        bossrush::RushWeatherTick(Ms());  // every pass, on or off: however a run ends, the weather goes back
        g_plScene.store(bossrush::g_rushScene.open);
        g_plForce.store(bossrush::g_rush.Active() ? 2 : g_rl.state != kRlOff ? 1 : 0);
        bossrush::ProviderTick();
        if (bossrush::g_pgWake) WaitForSingleObject(bossrush::g_pgWake, 33); else Sleep(33);  // a press on the boss run's page is answered at once
    }
    return 0;
}
}  // namespace roguelike

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    using namespace roguelike;
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "Roguelike", Log);
    if (NIOH3_CORE_HAS_V3(api) && api->mod_flag) g_on = api->mod_flag("Roguelike");
    g_core = bossrush::g_core = api;
    bossrush::g_on = g_on;
    fightopt::code::Start(api);  // so that every page knows a code of the Fight options
    PageOpen();
    if (const N3HudPartsApi* const h = (const N3HudPartsApi*)N3SvcGet(api, N3_HUDPARTS_SVC, 1)) {
        char ini[MAX_PATH]; snprintf(ini, sizeof ini, "%s\\Nioh3Roguelike.ini", g_dir);
        N3HudPartAdd(h, N3HUD_P_ROGUE, "Roguelike HUD", ini, "Roguelike", k_hud, (int)(sizeof k_hud / sizeof *k_hud));
        bossrush::RushHudPart(h, N3HUD_P_BOSSRUN, "Boss run HUD");
    }
    return 7;
}
extern "C" __declspec(dllexport) void Nioh3Mod_SetEnabled(int on) { Log("Roguelike: [Mods] Roguelike -> %d", on); if (bossrush::g_pgWake) SetEvent(bossrush::g_pgWake); }  // the worker sees it and ends the run
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandleA(0);
        GetModuleFileNameA(h, g_dir, sizeof g_dir);
        if (char* s = strrchr(g_dir, '\\')) *s = 0;
        LogStart();
        GrInit(B, Log);
        g_gr_mod = "Roguelike";
        bossrush::RlBossInit(h);
        if (HANDLE t = CreateThread(0, 0, roguelike::Worker, 0, 0, 0)) CloseHandle(t);
    } else if (reason == DLL_PROCESS_DETACH) LogFlushAtDetach();
    return TRUE;
}
