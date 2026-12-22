// Nioh3Training.asi - experimental training-mode RE probe (ally, bridge 4318).
// Command file <game>\Nioh3Training.cmd (one command per line, consumed on the game thread), log <game>\Nioh3Training.log.
// Commands:
//   pos                         log player position
//   ew [2 bag]                  Extra weapon slots probe (extra_weapons_game.h): log slots / style / in-hand bytes / ring; '2 bag' = equip that bag weapon into the put-away slot
//   spawn charId [dist] [owner]  load the character's resources (Load::Character native) then CreateDynamic next to the player
//   spawnq charId [dist] [angle] queued plain spawn (one after another), angle in degrees from the camera direction; spawnclear
//   ga|rx|sq what value         live [GroupAI] / [Reactions] / [SquadRules] setting (settings ABI numbers: group_ai.h / reactions.h / squad_rules.h), not saved
//   dyn a0 a4 a5 a6 [fwd]       native CharacterCreateDynamic 1C0C5E0(a0, &{player+fwd}, yaw, a4, a5, a6)
//   act id                      ActivatePlacement 1180740(id, 0, 0, 0)
//   lchr id                     Load::Character native A42A7C(loader, id) using the loader captured by the trace hook
//   mission id slot start       MissionRequestById 2239600(id, slot, start, {101 1000000 10100 0..})
//   call rva a b c d            raw native call with four integer args (RE only)
//   dump                        log-only: actors, registry (c0+0x48), player words; also auto on the no-owner path, then boss words (bridge 4650)
//   actors                      list the live actor table (mgr [4745348]+B98 intrusive hash set, node = actor+E0)
//   despawn [all|last|N]        delete actors spawned by this ASI (found by diffing the actor table around CreateDynamic; native delete 2BF7E8)
//   kill [last|N] [drop]        native Character::EnemyForceKill 786C84 on a spawned actor (drop=1: ...WithItemDrop)
//   gauge <id> / ungauge <id>   UI::ShowBossGauge / UI::HideBossGauge natives (1D115D4 / 1C208BC)
//   yaw                         log camera yaw (deg), player pos, forward convention
//   fwdmode <0..3>              forward convention: 0 (sin,cos) 1 (cos,sin) 2 (-sin,cos) 3 (cos,-sin) on (x,z)
//   autogauge <0|1>             show boss gauge after each spawn (default 1)
//   phase <ms>                  mission-switch phase sampling interval in ms (default 500); the log window after 'mission' is 60 s
//   stage                       log the stage streamer: world byte, main cell id, init state, loaded cells (stage mgr [45B9E58]+500)
//   warp x y z yaw              native Player::SetPos tail (position, physics, actor-manager, stream centre, path init) - no mission load
//   arena charId x y z yaw bx by bz [bossYaw]  live arena swap: Load::Character + warp the player to x y z, hold him there until the
//                               stage streamer reports ready, then CreateDynamic the boss at bx by bz; logs ms from command to control
//   mworld id [id..]            log mission record world byte (+15C) for mission ids (record = 377B38([[45B9E30]], id))
//   oworld world start [white]  World::WarpOtherWorld native request (22399B8: mission 0 = stay in this mission, new world byte + start
//                               point); white=1 uses the WhiteOut variant's transition flags. Starts the 60 s phase log.
//   fnow missionId [start]      Fight now through the C API (Nioh3Training_FightNow): in-place swap when the row is in Nioh3Training_arenas.tsv and in this world, else the native request
//   preload                     Nioh3Training_Preload: request the models of the nearest bosses of this world
//   bbm id [notify] / bbmend    native Mission::BossBattleMode / BossBattleModeEnd replica (HUD/BGM mode, bridge 4576); bossmode 0|1 [notify]; flag id [val] = SetMissionFlag
//   dump                        also (bridge 4717) wrapper words of live registry rows and +0..0xFF of every non-player actor: run it in a native boss fight
//   ownerwait ms / owneract 0|1 owner fallbacks for the arena swap (ini OwnerWaitMs / OwnerActivate)
//   swap 0|1                    arena swap Enable at run time
//   team / setteam id t         (bridge 4878) log the team id [[actor+B0]+10] of every actor / write one; teamfix 0|1 [enemyTeam]; forceowner N (1 = reproduce owner = player)
//   perc [id] / percnear [m] / percfix N / percdiag 0|1 / inject [id] / bpoke off size val / mon [id]  (bridge 5201) perception list diag + player inject fix
//   train id [dist] / retry / trainstop  (bridge 4942) no-load training session: summon here (any world), player NoDeath, reset round without a load; hp / nodeath 0|1 / recover
// Config Nioh3Training.ini [ArenaSwap]; table Nioh3Training_arenas.tsv (tools/gen_arena_table.py). Exports: Nioh3Training_FightNow / _Preload / _Version.
// Trace hooks (log only): CreateDynamic native 1C0C5E0, Load::Character native A42A7C.
#include <windows.h>
#include <stdatomic.h>
#include "../../common/gamerva.h"
#include "../../controller_features.h"  // human 2026-12-13 [General] ControllerFeatures = 0: no controller reads
#include "../../shared/hookchain.h"  // TASK #163042: chain-correct patches at shared sites
#include "../../common/fightlog.h"
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include "../../common/ini_defaults_gen.h"  // TASK #142228: shipped default changes reach an updated ini

#include "../../common/mod_base.h"  // B, g_dir, Log, TrIniPath, inline hooks, Rd64 (common/, TASK #186060)
#include "crashlog.h"  // AI overhaul d87: fault recorder (CRASH? lines), developer-only (dev ini [Debug] CrashLog)
#include "../../common/site_hooks.h"  // step 4a: Common owns 3B3A28 and the 56529C chain (TASK #195642)
#include "../../common/game_read.h"  // ActorCtrl / GameRead for every header below (rewrite M8 follow-up #158766)
#include "../../common/game_readers.h"  // gap-2 readers: PlayerChar, stage, GameState, SeqState, ActorByHandle (section 3.5 step 1)
#include "../../common/boss_spawn.h"  // shared with Nioh3Jumpscare: resources, CreateDynamic + team fix, owner pick, delete / fade, actor HP
#include "../../common/boss_gauge.h"  // the boss HP bar game calls, shared with the Bosses tool (tools/bosses; batch A2)
#include "../../common/tool_bind.h"  // hidden tools (Core v4 services): the Bosses tool owns FindWrapper when installed
#include "../../shared/gate_ctx.h"  // gate.* / fight.lesson / training.retry ctx keys: Training never looks Boss Rematch up
#include "../../shared/sc_actor_ctx.h"  // sc.actor.* ctx slots: soul-core yokai for 'Soul core damage'
#include "../../common/ef_svc.h"  // EngineFix overlay / menustate services (batch D), export fallback
#include "../../shared/session_ctx.h"  // session.mode / training.* ctx keys EngineFix reads instead of our exports (2.0.28 layers audit)
#include "../../shared/abi/bosses_abi.h"
#include "../../common/scene_read.h"  // shared with Weather / Nioh3Jumpscare: online / co-op and event-scene checks
#include "../../training/dr_access.h"  // step 4c: DarkRealm objects live in Nioh3DarkRealm.dll
#include "../../training/trips_access.h"  // batch C: the arena place engine + arena table live in Nioh3Trips.dll (tools/trips)
#include "../../common/boss_gauge_calc.h"  // the boss bar owner / row rules (one copy; the Bosses tool uses the same)
#include "../../training/aggro_decl.h"  // Training's boss aggro (training/aggro.h, included from training_pump.h)
#include "../../training/combat_access.h"  // the fight hooks + Boss Rush modifiers live in the Combat tool (tools/combat, Nioh3Combat.dll)

#include "../../training/training_actors.h"  // player/actor table access, perception + aware fixes, despawn, kill, CreateDynamic/Load trace hooks
#include "../../training/training_spawn.h"  // boss creation, boss gauge + second bar, spawn candidates and the spawn tick
#include "../../training/training_boss_mode.h"  // stage log, warp, BGM, native boss battle mode, BossTick
#include "../../training/training_arena.h"  // flags + doors, arena swap tick, fallback roster, arena table load, dead-body despawn
#include "../../training/training_session.h"  // summon + training session: fight begin/finish, train start/retry/stop/tick, preload, roster log
#include "../../training/training_native_entry.h"  // native boss entry: placements, waves, sequences, roster, EnterTick
#include "../../training/training_area_load.h"  // area object + cell loader state, loader gate patch
#include "../../training/training_crossworld.h"  // player stream hold, cross-world warp (Xw/Xr), home capture, FightNowImpl
#include "../../training/training_entry_cover.h"  // entry load screen + cover, fade thread, bystanders, boss bar on entry
#include "../../training/training_pipes.h"  // Fight now entry, prewarm, BR pipe thread, ini save threads, RhTick, LeaveTick
#include "../../training/training_rush_flow.h"  // Boss Rush: arena travel (no boss), rush sessions (no retry / warp / gate), arena boss held
#include "../../training/training_gate.h"  // spawn gates (scan, spawn, use), native modal checks, slot hold, GateTick
#include "../../training/training_dialogs.h"  // return request, end-confirm, dialog open and CW2 hooks
#include "../../training/training_gold_ki.h"  // gold Ki style hook and gold quad painting
#include "hud_probe.h"   // AI overhaul: log-only memory search + hardware watch to find the HUD N/N counter (hs/hn/hl/hw/hr; TODO C2)
#include "camp_probe.h"   // AI overhaul: log-only enemy camp probe (campscan / campwatch; TODO 5.5)
#include "../../training/training_commands.h"  // phase sampling and the Nioh3Training.cmd command parser Exec
#include "../../training/training_ki_break.h"  // Ki break log, action log, idle hold eligibility, Boss Match defaults, KiBreakTick
// ---- AI overhaul (Main-AI-Overhaul, merged onto 2.0.28 on 2026-12-21): the enemy AI features, included after every Training object they read
#include "group_ai.h"  // [GroupAI]: capped + staggered group attack turns (MaxMeleeAttackers, StaggerMs, outer ring); includes reactions.h (types)
#include "dev_ini.h"    // d154: developer-only switches (Nioh3Training_dev.ini, never shipped)
#include "probe_log.h"  // observe-only GEST / CURSE / BUFF research logs (dev ini [Debug] GestLog, CurseLog, BuffLog)
#include "pick_log.h"  // observe-only PICK log of regular-enemy behaviour code / action changes ([Debug] PickLog)
#include "reactions.h"  // [Reactions]: enemies punish openings (heal, items, ninjutsu, weapon switch, bow aim); port of CE Nioh3_Reactions_v7
#include "encounter_cfg.h"   // [Encounter] fight membership / [Roles] Lean*: used by the squad rules
#include "ki_regen.h"   // [KiRegen]: regen-rate buff for ALL human enemies (bosses + our elites included); user 2026-12-05 22:31, simplified 2026-12-07
#include "squad_rules.h"  // [SquadRules]: DESIGN 10.4 tag-team rules (hold / forced moves), every rule off by default
static volatile LONG g_pst_atk_ok;  // defined below with the HP damage hook (tentative definition: pressure.h needs it)
#include "pressure.h"   // [Pressure] combo pressure: heat per enemy from your hit strings -> faster, steps out, higher punish chances (default OFF)
#include "aggmeter.h"  // [AggMeter] objective aggression numbers per window (coverage, gaps, attack starts, idle shares); log only, console `am`
#include "flank.h"      // [Flank] enemies spread around the player and close in (default OFF, experimental; MoveId 0 = log only)
#include "deflect_snap.h" // native deflect flag probe (ds / dp)
#include "deflect_ai.h" // [Deflect] enemy deflect hook: force the enemy's guard RAISE just before the player's hit lands (default OFF)
#include "repeat_esc.h" // [Repeat] repetition escalation: the player repeats himself -> enemies attack faster (needs [Pressure]; default OFF)
#include "tempo.h"     // [Tempo] lull breaker + passivity punisher (2026-12-13; rides on the combo-pressure attack-speed hook, needs [Pressure] + [GroupAI])
#include "readpunish.h" // [ReadPunish] enemies answer a pattern read with a quick dodge into a fast poke (bosses with a deflect / evade keep those)
#include "breakout.h"   // [Pressure] an enemy you keep hitting dodges out or pokes back in the gaps of your combo
#include "realm_probe.h"  // [observe] Tokoyo area (yokai pool) flips + the actions around them
#include "pulse.h"   // purple screen-edge pulse overlay
#include "secondwind.h"  // [SecondWind]: HP < 35 % countdown -> curse + full heal, 50 % per pack (d154)
#include "deflect.h"    // [Deflect] probe: force one enemy through guard 2061 -> 116x (the player's deflect chain) and log what it does (df run/hold/off)
#include "elite.h"   // [Spawns] every spawn rule: elites, field human / yokai adds, ninja squads, base bosses + reinforcements, BaseHold (DESIGN_VISION 9)
#include "adds.h"   // spawn helpers for elite.h: add-pocket data, per-visit state, our-spawn ring, mission-reload hold
#include "ai_master.h"   // [AiMaster] Enable: ONE switch for every AI feature incl. spawns (F10 Enemy AI tab checkbox, applied live)
static uint32_t ElResolveCmd(long long v, int* row) { return ElResolve(v, ElRnd(), g_el_set, row); }   // command `elite`: roster row / random / raw character id
#include "../../training/training_nofinisher.h"  // no-finisher / HP damage / AI-off / stagger hooks and NfTick
#include "../../training/training_debug.h"  // debug shots + freeze thread, menu pause thread
#include "../../training/training_field.h"  // catalog merge, field arrive, slots, AI cooldown boss list
#include "../../training/report_ctx_game.h"  // report state as Core ctx keys (shared/report_ctx.h): EngineFix's crash report reads them
#include "../../training/trips_fill.h"  // batch C: Training's host table for the Trips tool, TpPublish
#include "../../training/training_pump.h"  // game-thread pump hook, Worker thread (ini + hook install), DllMain
#include "../../training/menu/tr_pages_bridge.h"  // the C side of Training's menu tabs (menu/training_pages.cpp)
