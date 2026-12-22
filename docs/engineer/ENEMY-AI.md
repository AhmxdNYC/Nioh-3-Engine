# Enemy AI (`mod/enemyai`)

What the mod does, where each part lives, what it takes from the shared tools and how to check it. For an engineer who wants to change it.

The DLL holds two things:

- the **`[BossAI]` settings** (`boss_ai_cd.h`): attack cooldown, follow-up timing, groups attack together. They work while the overhaul is
  off. While it is on they are at stock and greyed out in the menu (`OffWhile=` in the manifest): both change the same attack timing.
- the **AI overhaul** (`ai/`): everything below. One switch, `[AiMaster] Enable` ("Enemy AI overhaul" on the Mods page), off by default, applied within a second.
  Off means stock enemies: hooks stay in and pass through, nothing is forced, nothing is spawned.

## Files

| File in `ai/` | Settings | What it does |
|---|---|---|
| `ai_run.h` | | start order and the game-thread tick; a fault in one feature turns off that feature only |
| `ai_host.h` | | everything from outside: tools, hooks, spawning |
| `ai_sites.h` | | struct offsets, read from game code |
| `ai_master.h` | `[AiMaster]` | the switch |
| `group_ai.h`, `veto_wait.h` | `[GroupAI]` | how many enemies may attack at once, how the turns are staggered, how fast the countdown runs |
| `reactions.h`, `roles.h`, `encounter_cfg.h` | `[Reactions]` `[Roles]` `[Encounter]` | punishes openings (healing, items, ninjutsu, bow aim, low Ki); who is in the fight; roles |
| `squad_rules.h` | `[SquadRules]` | tag-team rules |
| `pressure.h`, `breakout.h` | `[Pressure]` | long hit strings make the enemy faster; a way out in the gap between two swings |
| `readpunish.h`, `repeat_esc.h` | `[ReadPunish]` `[Repeat]` | an answer to a repeated attack: a dodge into the enemy's own fast poke |
| `deflect_ai.h`, `deflect_read.h`, `evade_ai.h` | `[Deflect]` `[Evade]` | bosses with a real deflect or evade use it against repetition |
| `flank.h` | `[Flank]` | enemies spread around the player |
| `tempo.h`, `aggmeter.h` | `[Tempo]` `[AggMeter]` | ends lulls; measures aggression (log only) |
| `ki_regen.h`, `secondwind.h`, `pulse.h` | `[KiRegen]` `[SecondWind]` | Ki regeneration; an enemy that gets up again, cursed; the purple pulse on the screen edge |
| `elite.h`, `adds.h`, `scatter.h`, `graves.h`, `spawndeny.h` | `[Spawns]` | extra enemies: when, which, where |
| `persist.h` | `[Spawns] PersistSpawns` | "Persist Spawns During Session": what every group got, kept in memory until the game is closed |
| `hud_count.h` | `[Spawns]` | counts the extra enemies in the "Enemy base" objective |
| `force_lock.h` | `[ForceLock]` | one move at a time; a running grab is never cancelled |
| `dev_ini.h` | `Nioh3EnemyAI_dev.ini` | switches for testing; the file is not shipped |

## Rules that must stay

- Allies, neutrals and mission actors are never touched.
- Yokai bosses keep their own moves; nothing is forced on them. Mages and alchemists choose their own moves too.
- Extra enemies come from the game's original groups only, never from an enemy this mod added and never from a revenant.
- No extra enemies in Demon scrolls, on the Battlefield of Carnage or in a Training / Boss Match session. If the Demon scroll flag cannot be found, all spawning is off.

## Persist Spawns During Session

Off (default): a load (rest, death, warp, save) clears every group and it is rolled again. On: the group gets the same extra enemies again,
or the same nothing. A decision has two parts, the adds and the human bosses, and is stored per map, mission and group (camp or pocket). It is
always stored, so ticking the box keeps what the groups have at that moment. Things to know:

- a part that was never rolled stays open: a group first seen from closer than `EliteMinM` gets no boss that visit and may still roll one later;
- a camp and a pocket within 40 m are one group; the camps of one base answer for themselves, and the boss and reinforcement limits count
  remembered enemies that do not stand yet;
- without a load, a group is placed again only after you were over 150 m away for `EliteResetS`, and whoever is still alive is not placed twice;
- a group that looks different while it loads in (yokai instead of humans) gets 10 s, then nothing for that visit;
- the spots are chosen anew each time. The Biwa Boku-boku at graves keeps its answer too, as long as the graves are there.

## What it takes from others

| From | For | When it is missing |
|---|---|---|
| Combat | the boss list (which enemies must never be forced) and the hit callbacks | the overhaul stays off |
| Bosses, service `summon` v2 | building, tracking and removing extra enemies | no extra enemies |
| Bosses, service `bosses` | the bosses behind that list, setting an enemy's HP | the overhaul stays off |
| GameState | loading state | no extra enemies |
| Menu, service `overlay` | the pulse (layer 6) | no pulse |

Training is not needed. The mod only reads the shared "a session is running" keys (`mod/shared/session_ctx.h`).

`summon` v2 is new with this mod (`mod/shared/abi/summon_abi.h`, code in `mod/tools/bosses/enemies_*.h`): one queue of regular enemies for
every mod that wants them. An enemy made there is not a boss: it is in no boss list and has no HP bar. The tool picks a free owner placement,
holds the resources until the last actor is gone, and can watch for a fall through the floor.
A spawned enemy takes the team of its owner placement. The service prefers owners on a hostile team, lends any other owner the enemy team for the
call, and for 3 s puts an enemy that still stands on the player's or a neutral team on the enemy team (`TeamEnforce`).

## Finding the game code

- Functions and globals: `mod/Nioh3Training/rvas.json` (byte patterns; `mod/common/rvas_gen.h` is made from it).
- Struct offsets: `ai_sites.h`. Each is read out of two instructions in two different functions, and both must agree.
- The three hook groups with patterns of their own (`scatter.h`, `graves.h`, `hud_count.h`) search in the same single pass.
- Not found, or found twice: that feature stays off and the log says so.
- Hooks go through `mod/shared/hookchain.h` and are claimed in Core's ledger first.

## Tests

- `py -I tests\run_enemyai_tests.py` (part of `build.bat`): one C test per part in `tests/ai`, no game needed.
- `py -I tests\ai_sites_test.py [dump ...]`: every address and offset against the decrypted game images, where there are any.
- `mod/tools/bosses/tests/enemies_calc_test.c`: the queue of the summon service, including random sessions that check that every resource is given back.

## The data headers

The `ai/*_gen.h` files are tables made from the game's own data. The scripts are in `mod/enemyai/tools`; their inputs are unpacked game files and
sheets made from them, so those are not in the repository. After a game update, run them again in this order:

1. `add_dlc_files.py` (new move files), `gen_rx_header.py`, then `gen_sq_header.py`, `gen_roles_header.py`, `gen_cancel_header.py`
2. `gen_deflect_ai_header.py`, `gen_evade_acts.py`, `gen_dodge_moves.py`, `gen_fast_poke.py`, `gen_grab_init.py`
3. `gen_adds_all.py`, `gen_base_roles.py`, `gen_arena_zones.py`

`dlc_gen.h`, `elite_kind_gen.h`, `elite_types_gen.h`, `elites_gen.h`, `grab_exempt_gen.h` and `harmless_gen.h` have no script here; their first lines say where they come from.
