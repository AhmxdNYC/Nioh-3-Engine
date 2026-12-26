// rl_boss.h - Roguelike's "Boss run": the player's own character and gear against bosses only, each in a new arena, with a card after each boss. The run itself, its page, its
// records and its end (Return, Fight again, refill) are the same code as Boss Rush's: common/boss_run. Here: whose it is, and that only one of the two runs of this mod
// can be on. It takes no hold on the saves and puts nothing away: that belongs to the full run alone (rl_driver.h).
// Its own files beside the DLL: Nioh3Roguelike_bossrun.txt (settings), Nioh3Roguelike_bossrun_records.tsv; places in Nioh3Roguelike.ini [BossRun].
// Same worker as the full run. Included by roguelike.cpp at file scope, after rl_driver.h and rl_config.h (inside namespace roguelike).
#pragma once
#define BR_ID "Roguelike"
#define BR_LOG "Roguelike boss run"
#define BR_NAME "Boss run"
#define BR_TITLE "Roguelike"
#define BR_LOW "boss run"
#define BR_PAGE "page.Roguelike"
#define BR_SEC_A "BossRun"
#define BR_INI_A "Nioh3Roguelike.ini"
#define BR_LISTS_A "Nioh3Roguelike_bossrun.txt"
#define BR_RECORDS_A "Nioh3Roguelike_bossrun_records.tsv"
#define BR_CARDS 1
#include "../common/dlc_read.h"
#include "../shared/abi/hudparts_abi.h"
#include "../shared/n3modules.h"
#include "../common/gear_gate.h"
#include "../common/trips_state.h"
#include "../shared/assist_ctx.h"
#include "../shared/abi/stylemeter_abi.h"
#include "../shared/abi/weather_abi.h"
#include "../common/combo_bind.h"
#include "../common/session_hold.h"
#include "../common/boss_favs.h"
#include "../common/leave_row.h"
#include "../common/fight_options.h"
#include "../common/arena_points.h"
#include "../common/boss_rosters.h"
#include "../common/list_pick_calc.h"
#include "../menu_navigation.h"
#include "../common/boss_run/bossrush_calc.h"
#include "../common/boss_run/bossrush_fight_calc.h"
#include "../common/boss_run/bossrush_page_calc.h"
#include "../common/boss_run/bossrush_style_calc.h"
#include "../common/boss_run/bossrush_weather_calc.h"
#include "../common/boss_run/bossrush_end_calc.h"
#include "../common/boss_run/bossrush_picks_draw.h"
#include "../common/boss_run/bossrush_acts_calc.h"
#include "../common/boss_run/saved_runs_calc.h"

namespace bossrush {
#include "../common/boss_run/bossrush_base.h"
#include "../common/boss_run/bossrush_tools.h"
#include "../common/boss_run/bossrush_state.h"
#include "../common/boss_run/bossrush_mods.h"
#include "../common/boss_run/bossrush_game.h"
#include "../common/boss_run/bossrush_records.h"
#include "../common/boss_run/bossrush_hud.h"
#include "../common/boss_run/bossrush_style.h"
#include "../common/boss_run/bossrush_picks_build.h"
// the player's own build, for the cards that suit it (rl_driver.h)
bool RcOwnAsk() { return roguelike::RlOwnAsk(); }
bool RcOwnGet(n3run::PickOwn* o) { return roguelike::RlOwnGet(o); }
#include "../common/boss_run/bossrush_picks.h"
#include "../common/boss_run/bossrush_gate.h"
#include "../common/boss_run/bossrush_driver.h"
#include "../common/boss_run/bossrush_weather.h"
#include "../common/boss_run/bossrush_page.h"
#include "../common/boss_run/menu/boss_rush_picks_menu.h"
#include "../common/boss_run/menu/boss_rush_menu.h"
#include "../common/boss_run/menu/boss_rush_saved_view.h"
#include "../common/boss_run/bossrush_reset.h"
#include "../common/boss_run/bossrush_page_ui.h"
#include "../common/boss_run/bossrush_provider.h"
#include "../common/boss_run/bossrush_pass.h"

const char* RushHostWhy() { return roguelike::g_rl.state == roguelike::kRlOff ? nullptr : roguelike::RlOver(roguelike::g_rl.state) ? "the full run still ends" : "a full run is on"; }
void RushSettingsRead() { g_rushCfg.picks = true; }  // cards are what this run is
bool RushPracticeOn() { const int st = ReturnInfo(); return st > 0 && (st & N3TRIPS_ST_PRACTICE); }  // from the Trips tool: a practice boss in the run's arena is replaced
// its two combos, the names as in the manifest: the Style Meter's score on the end card, a random weather for each fight
bool RushStyleIsOn(uint64_t now) { static N3ComboSlot slot; return N3ComboIsOn(&slot, g_core, "Roguelike", "StyleMeter", now) != 0; }
bool RushWeatherIsOn(uint64_t now) { static N3ComboSlot slot; return N3ComboIsOn(&slot, g_core, "Roguelike", "Weather", now) != 0; }
const N3Reset* RushReset() { return &roguelike::g_rlPageKit.reset; }
bool RushRhythmWant() { return roguelike::RlRhythmWant(); }  // one switch for both runs
void RushRhythmSet(bool on) { roguelike::RlCfg c = roguelike::RlCfgGet(); c.rhythm = on; roguelike::RlCfgSet(c); }
const char* RushRhythmHelp() { return roguelike::kRlRhythmHelp; }
void RushPlayFull() { roguelike::RlCfg c = roguelike::RlCfgGet(); c.play = roguelike::kPlayFull; roguelike::RlCfgSet(c); }  // the page follows (rl_play.h)
const char* RushPlayHelp() { return roguelike::kRlPlayHelp; }
bool RushShareHere() { return roguelike::g_rlp.share && !g_rush.Active(); }
void RushShareOpen() { roguelike::g_plShare.store(true); }  // the page follows (rl_play.h)
void RlBossInit(HMODULE self) { BaseInitPaths(self); g_pgWake = CreateEventW(nullptr, FALSE, FALSE, nullptr); }
}  // namespace bossrush

namespace roguelike {
const char* RlOtherRun() { return bossrush::g_rush.Active() ? "a boss run is on" : nullptr; }
}  // namespace roguelike
