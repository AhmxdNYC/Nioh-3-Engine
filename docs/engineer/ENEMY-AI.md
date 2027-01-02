# Enemy AI (`mod/enemyai`)

What the mod does, where each part lives, what it takes from the shared tools and how to check it. For an engineer who wants to change it.

The DLL holds two things:

- the **`[BossAI]` settings** (`boss_ai_cd.h`): attack cooldown, follow-up timing, groups attack together. They work while the overhaul is
  off. While it is on they are at stock and greyed out on the Advanced page: both change the same attack timing.
- the **AI overhaul** (`ai/`, by Hennadiy1): everything below. One switch, `[AiMaster] Enable` ("Smarter enemies" on the Enemy AI tab), applied within a second. Its shortcut is `[AiMaster] SwitchKey` with `SwitchKeyShift` (Shift+U, `ai/master_key.h`): it flips `Enable`, keeps every other setting and says "Enemy Encounters: Enabled / Disabled". If the mod is off on the Mods page, also from game start (`LiveToggle=1`: loaded and idle), it writes `[Mods] EnemyAI=1` first, the way that page does.
  The mod itself is off as shipped (`DefaultOn=0`, like Soft Lock). The first time the overhaul runs because the player wants it, it writes `[Mods] SoftLock=1` as well, once (`MkSoft`, `[AiMaster] SoftLockGiven`); after that Soft Lock is the player's.
  Off means stock enemies: hooks stay in and pass through, nothing is forced, nothing is spawned.

The other rows of the tab (`choices.h`, live too): Strength (`[AiMaster] Strength`: attackers at a time and attack rate), Extra enemies (`[Spawns] ExtraEnemies`),
Random spawns (`RandomSpawns`), Keep scrolls and crucibles fixed (`KeepFixed`), Ambushes, Second wind. The page **Advanced** at the end of the tab is the mod's own (`page.EnemyAI`: `advanced_page.h`, pure parts `advanced_page_calc.h`, ini and
clipboard `mod/shared/clip_text.h` through `ai/advanced_io.h`): which world (random, kept places, a new one, back to the master world), the world codes (a code is pasted from the clipboard, the page has no text box) and the three `[BossAI]` settings.
Every other key is ini-only and read at game start.

Whose fight it is (`ai_host.h`, `AiOwners`, asked every 250 ms):

- **A boss with a difficulty of its own is up** (Combat `mods_info`: Boss Rush, One boss, the Boss run): the whole overhaul keeps out until that fight is over,
  helpers of the boss included. Without a difficulty (Default) nothing is sent, and the overhaul works there.
- **A Roguelike run is live** (Combat `run_info`): the enemies think with the overhaul, but get no extra enemies, ambushes or second wind of ours.
- **That run has the combo with Enemy AI on** (Mod Combos page, on by default): it asks for smarter enemies through the Combat tool's service `runmind`
  (`shared/abi/runmind_abi.h`: on, attackers at a time, attack rate). That counts instead of the player's own rows, bosses of the run included unless they have a rhythm of their own (`bossRhythm`), and ends with the run
  (or 3 s after it was last said). The hooks are in from game start, whatever the switch says, so nothing is installed in a run. The three `[BossAI]` settings are at stock meanwhile.
- **Stun rule** (`ai/stun.h`, in such a run only): while the player is stunned or on the floor (motion 30000 .. 39999) nobody starts an attack; a swing under way finishes.
  The log line `STUN` has the motion number, `AI COST` the time per frame with three enemies or more.

## Files

| File in `ai/` | Settings | What it does |
|---|---|---|
| `ai_run.h` | | start order and the game-thread tick; a fault in one feature costs that feature one frame, five in a row (each within a minute) turn it off, the others go on. `online.h` is the exception: one fault there and the overhaul stays off |
| `ai_host.h` | | everything from outside: tools, hooks, spawning |
| `ai_sites.h` | | struct offsets, read from game code |
| `ai_master.h` | `[AiMaster]` | the switch, and the rows of the tab |
| `choices.h` | `[AiMaster] Strength` | what the rows mean in numbers, and when the overhaul runs (pure) |
| `online.h` | - | online co-op: the overhaul is off while somebody else can be in your session (connected and 2 players or more, or the play mode is visitors / expedition, or nothing can be read). What we added is taken away. Only log lines (`ONLINE`), nothing is sent |
| `group_ai.h`, `slots.h`, `slots_tick.h` | `[GroupAI]` | attack turns: how many enemies may attack at once, who is next; how fast the countdown runs |
| `yokai_boss_gen.h` | `[GroupAI] AggressionYokaiBoss` | the characters that are yokai bosses, out of the game's character table (`tools/gen_yokai_bosses.py`). In his own fight (boss bar) such a boss gets none of the turns, pressure and forced moves, only this percent (300 as shipped: a third of the wait) on his wait before the next attack; the game counts that wait in whole steps, so the fraction is carried (`GaCarryDt`) |
| `iframe.h`, `iframe_tick.h` | `[GroupAI] RespectIFrames` | nobody starts an attack while you cannot be hit |
| `burst.h`, `burst_acts_gen.h` | `[GroupAI] OneBurst`, `BurstGapMs` | one enemy at a time in a burst attack (the red ones a Burst Break answers), a pause after it; the others do another attack. What is red is read out of the attack itself while you play (`BuNow`, `BuHere`), so it always goes with `red_moves.h`; the table (`tools/gen_burst_acts.py`, the game as shipped) only for an attack that is not found |
| `still.h` | `[GroupAI] StillMs` | an enemy who may attack but has stood on one spot for 2 s attacks, or dashes at you; also 0.4 s after a finishing move of yours, one by one (`STILL` lines) |
| `breakoff.h` | `[GroupAI] BreakOff` | a human enemy ends his string of attacks when you are out of reach, and follows |
| `reactions.h`, `roles.h`, `encounter_cfg.h` | `[Reactions]` `[Roles]` `[Encounter]` | punishes openings (healing, items, ninjutsu, bow aim, low Ki); who is in the fight; roles |
| `squad_rules.h` | `[SquadRules]` | tag-team rules |
| `pressure.h`, `breakout.h` | `[Pressure]` | long hit strings make the enemy faster; a way out in the gap between two swings |
| `spin_punish.h` | `[SpinPunish]` | the katana's Severing Spin: enemies leap out of it, stab you between its deflect and its blow, and right after it |
| `readpunish.h` | `[ReadPunish]` | an answer to a repeated attack: a dodge into the enemy's own fast poke. Weapon attacks and, since 2026-12-31, martial arts: three uses within 7 s, then up to four enemies answer each time, two for a weapon attack. |
| `seen.h`, `seen_tick.h` | none | what each enemy has seen you do: his own memory, used by every answer to a repeated attack ("What each enemy has seen" below) |
| `deflect_ai.h`, `deflect_read.h`, `evade_ai.h` | `[Deflect]` `[Evade]` | bosses with a real deflect or evade use it against repetition |
| `steer.h`, `steer_tick.h`, `steer_sites.h`, `flank.h` | `[Flank]` | whoever may not attack yet walks to your side, your back or in front of you |
| `lane.h` | `[Flank] Narrow` | rows in a corridor, on a bridge or in a corner instead of a heap ("Narrow places" below) |
| `scream.h`, `scream_tick.h` | `[Scream]` | when an Ubume or a Yamabiko holds you with a scream, one of the others hits you ("Scream" below) |
| `ledge.h`, `ledge_tick.h` | `[Ledge]` | an enemy who stands or paces in front of a small step comes straight at you and jumps it ("Ledges" below) |
| `unstick.h`, `unstick_tick.h` | `[Unstick]` | an enemy who pushes against a door, a table, a corner or somebody else walks round it ("Stuck on things" below) |
| `pursuit.h`, `pursuit_tick.h` | `[Pursuit]` | who fights you stays on you, and notices what runs past in front of him ("What enemies see, and how long they stay on you" below) |
| `base_sections.h`, `base_tick.h` | `[Pursuit]` `BaseSection` | an enemy base comes one section at a time (same chapter) |
| `chara_file_gen.h` | | character -> his move file |
| `tempo.h`, `aggmeter.h` | `[Tempo]` `[AggMeter]` | ends lulls; measures aggression (log only) |
| `ki_regen.h`, `secondwind.h`, `pulse.h` | `[KiRegen]` `[SecondWind]` | Ki regeneration; an enemy that gets up again, cursed (`AlwaysOne`, off as shipped: one of every group for certain, `secondwind_one.h`); the purple pulse on the screen edge |
| `elite.h`, `adds.h`, `scatter.h`, `graves.h`, `spawndeny.h` | `[Spawns]` | extra enemies: when, which, where. An enemy another mod called through the summon service (Training's Regular enemies) is played like the game's own and belongs to no group of ours (`AdGuests` in `adds.h`, `GUESTS` line) |
| `popin.h` | | nobody of ours appears before your eyes or at a shrine ("Where and when they appear" below) |
| `region.h` | | who belongs where: the cast changes slowly over the map |
| `blacklist.h` | `[Spawns] AddBlacklist` | enemies the mod never adds, by name (all variants) or key; shipped with the Jailer Oni. Whoever picks somebody asks `AddBlocked`; who is a member of a group asks `SpawnDenied` |
| `late_wave.h`, `late_tick.h` | `[Spawns] LateWavePct` | late arrivals: part of an add event comes when half of the fight is dead |
| `found_groups.h`, `found_tick.h` | | a group on no list is made while you play |
| `ambush.h`, `ambush_zones_gen.h` | `[Spawns] Ambushes` | ambushes: which places are armed, when a fight starts there |
| `ambush_place.h` | | in a fixed world: which ambush started where, so the same one comes there again (`Nioh3EnemyAI_ambush_places.tsv` beside the DLL) |
| `hell_keep.h` | | nobody of ours within 22 m of a lesser crucible, and no adds for the crucible's own wave enemies (they count as a group in the tables, 20 m): only the written waves of `crucible_hand.h` come there |
| `half_moves_gen.h` | | halves of moves (the landing of a leap, the second part of a string: first hit within 4 frames) that are never started by themselves, and the files with a bow or a gun (`tools/gen_half_moves.py`; used by `reactions.h`, `squad_rules.h`, `slots.h`) |
| `solo.h`, `solo_tick.h`, `solo_spots_gen.h` | `[Spawns] AmbushSoloPct`, `AmbushEmptyPct` | a weak enemy who stands all alone is a trap: bait, or gone and an ambush at his place. `SoHard` = places by hand where the trap always springs, whatever the ground (one: the road behind Naito Masatoyo's camp in Warring States) |
| `ambush_site.h` | | does the ground here do for a fight (level, open, dry)? |
| `cue.h`, `rest.h` | `[Spawns] AmbushSound`, `AmbushFlash` | a drum and a flash for an ambush, off by default; you kneel at a shrine |
| `ground_fit.h` | | a formation fitted to hills, ledges and walls (`FORMATION` lines) |
| `fixed_place.h`, `fixed_tick.h`, `fixed_nat_gen.h` | | one place in the world and one heading for every added enemy that a code decides, the same at every visit and after a new start (`PLACES` lines, `Nioh3EnemyAI_places.tsv` beside the DLL, `tools/gen_fixed_nat.py`) |
| `clip.h`, `clip_tick.h` | | whoever of ours is below the ground, at any time, is taken away and comes again with the wave entrance (`CLIP` lines, `elite.h` ElFell) |
| `wave_show.h` | | the 70 fights in waves of the ambushes; developer test: `TEST 1` to `TEST 70` in "Enter A Code" with `Nioh3EnemyAI_dev.ini` `[Spawns] TestEntrance` |
| `persist.h` | `[Spawns] PersistSpawns` | "Same random spawns all session": what every group got, kept in memory until the game is closed |
| `spawn_seed.h`, `spawn_seed_game.h` | `[Spawns] RandomSpawns`, `KeepFixed`, `WorldCode` and the code keys | the world: the master world everybody starts with, spawn codes |
| `world_hand.h` | none | the master world by hand: who of ours comes to each of the 1633 groups outside of the Crucibles, and the idea of it |
| `crucible_hand.h` | none | who comes with every wave of the 31 lesser crucibles and of the wave fights inside the greater ones, by hand |
| `dojo.h` | none | nobody of ours in the dojo |
| `greater_hand.h`, `greater.h` | none | who stands where in the eight greater Crucibles, by hand; how a place of theirs lives |
| `grudge.h` | `[Spawns] CrucibleGrudges` | the Grudge Spirits of the greater Crucibles: 18 of the game's 119 stay, 30 places get somebody of the cast, the rest is empty (`GRUDGE SPIRITS` line) |
| `crucible.h` | `[Spawns] CrucibleAdds` | extra enemies for every wave of a lesser crucible or a battle scroll |
| `axe_loop.h` | `[LoopPunish]` | the axe's Tornado Edge and Mad Spinner, the spear's Windmill (armour all the time, no end of their own): out of its reach, shots into it, everybody at the moment it ends |
| `area_punish.h`, `area_tick.h`, `area_moves_gen.h` | `[AreaPunish]` | the other martial arts that clear a whole group (32): free once, shut down at every other use within 7 s where three or more enemies are near ("Area arts" below) |
| `spin_break_gen.h` | | how hard each fast poke pushes (`tools/gen_spin_break.py`), for `spin_punish.h` |
| `jailer.h`, `jailer_gen.h` | `[Spawns] JailerOni` | who stands where the game puts a Jailer Oni (`tools/gen_jailer_swap.py`) |
| `boss_swap.h` | `[Spawns] BossSwaps` | other bosses at 23 places (8 of them in the wave fights of A Sinister End, where the script waits for the fight and not for a character), on as shipped |
| `field_return.h` | `[Spawns] FieldBossesReturn` | beaten open field bosses come back with a rest, on as shipped |
| `field_boss.h`, `field_boss_gen.h` | `[Spawns] NewFieldBosses`, `NewMissionBosses` | 25 more bosses in the open field and 23 in main missions, fixed places, most of them alone and the weaker ones with exactly two easy enemies, on as shipped (`FIELD BOSS` and `MISSION BOSS` lines, `tools/gen_field_bosses.py` from `tools/field_bosses.tsv` and `tools/mission_bosses.tsv`). An added field boss stands where he is easy to reach (`tools/boss_reach.tsv`: at most 105 m from a shrine and 140 m on foot, no cliff around one who leaps; `field_boss_test.c` holds it, three known exceptions); one who falls to his death was not beaten and comes again. Nobody of ours comes with Nue on the bridge in Heian (a swapped boss): the two Dwellers of that place are two Oni-bi of thunder (`boss_limit.h` below) |
| `new_boss.h` | (goes with `NewFieldBosses`, `NewMissionBosses`, `BossSwaps`) | nobody of ours within 35 m of a boss the mod adds: his places are read from `field_boss_gen.h`, so a boss added to the tables is covered at once, and any other boss with a bar where the game has none is found by looking (`ElNewBoss`). His own companions of the table (`FbWho.n`) come with him; `[Spawns] NewBossCompany` 0 = without them |
| `empty_ground.h`, `empty_ground_gen.h` | `[Spawns] EmptyGround` | two or three regular enemies at 6 places of the open field with nobody of the game within 40 m, in any Journey, and no ambush place within 80 m; and since 2027-01-01 25 groups of three in Bakumatsu (humans or yokai, base game only) where nobody of the game stands within 35 m: ground farther than 60 m from anybody was 12 % of that map, now 3 %. No ambush is chosen or begins within 35 m of such a group (`AbEg` in `ambush.h`); an ambush takes no notice of them before they have noticed you (`g_ab_ignore`, `EMPTY GROUND` lines, `tools/gen_empty_ground.py` from `tools/empty_ground.tsv`) |
| `field_map.h` | `[Spawns] BossMarkers` | marks on the game's map for the new and the swapped field bosses, a picture of the overlay (layer 9), off as shipped (`BOSS MARKERS` lines) |
| `map_travel.h` | `[Spawns] BossTravel`, `BossTravelKey` | for testing: right to a boss (the map's own confirm button on his mark, the key, or the list of the Advanced page), in the open field and in his mission; or to any place under the map's cursor, in missions to the nearest shrine, reached or not. All with the game's own fast travel. The confirm button goes to locked shrines too. No shrine is noted or unlocked. Never onto ground that hurts, lava and the like (`hazard_gen.h`, the game's own area boxes; no boss of ours stands there either). Off as shipped (`BOSS TRAVEL` lines) |
| `red_moves.h` | `[Spawns] NewRedAttacks` | other attacks are the burst attacks, on as shipped: single swings that stand alone, 1 to 3 per enemy, no strings. 97 of the 130 move files with red attacks (`red_moves_gen.h`); the others have only grabs or attacks that cannot be guarded, nothing better than their own, or share the file with the player. Who uses a file comes from the character table (`tests/ai/red_links_gen.h`), DLC bosses included. Yoritomo (`FA5FBD42`) by the game's own timed events: the second of his two dashes is red, in the Dark Realm too, and the way into it (0x4E42) is not |
| `boss_curse.h` | `[Spawns] BossCurse` | the bosses of `field_boss.h` are cursed on the Enlightened One's and Nioh's Journey, always, on as shipped: the game's own function that curses a standing enemy (2307BA4, by its code) is called once when he has come, as they have no placement whose bits (+80: 0x80, 0x100) would ask for it. Their companions are not, like those of the game's bosses; swapped bosses (`boss_swap.h`) have the bits of the placement, but the game never curses anybody again who is in its list of beaten cursed enemies, and one who has come back is: they are cursed the same way when they stand there without it, never twice. Such a one also has a mark on his placement in memory (+122) with which the game takes the curse off again every tick: it is cleared first, the list in the save is not touched. The log looks 2 and 10 seconds later and says `still cursed` or `has LOST the curse` (`BOSS CURSE` lines, `tests/ai/boss_curse_test.c`, `boss_curse_tick_test.c`) |
| `archer.h` | `[Spawns] ArcherRate` | human archers (32 soldiers and one ninja with a bow in the character table) shoot at 150 % of the game's rate as shipped: the game's bow behaviour sets a pause of 180 units (1/60 s) before each arrow, and it is cut so that the whole time from arrow to arrow becomes 2/3, never below a third of the pause. Raising the bow, loosing and reloading stay. The attack countdown and the turns have no part in bow shots. Guns run through the same behaviour and are left out by the weapon check (`ARCHERS` lines, `tests/ai/archer_test.c`). Who draws a bow farther away than `ShotCm` needs no attack turn (`GaBowShot`): his file has no `SQF_NOCAP`, so with all turns taken his wish was cancelled and he stood there with the bow drawn. |
| `boss_limit.h`, `boss_places_gen.h` | `[Spawns] NearBossMax`, `NearBossMorePct`, `NearBossRadiusM` | near a boss of the game (35 m since 2027-01-01; `NearBossM` 50 before, which left roads beside a boss empty) two extra enemies at most, three at a third of them, always the same ones (`BOSS LIMIT` lines, `tools/gen_boss_places.py`). A boss the mod puts there (`boss_swap.h`, `field_boss.h`, or anybody with a boss bar at a place that is no boss place of the game) is no such place for groups, and he belongs to no group and brings nobody (`ElNewBoss`). But a swapped boss with company of his own (`kFbWith`: Nue on the bridge in Heian, where the two Dwellers of that place are two Oni-bi of thunder while he stands there, `kBsMate` in `boss_swap.h`) has nobody else of ours within `NearBossRadiusM`: no group, red grave, rolled enemy or ambush, until he is beaten. **Ambushes never come near a boss of the open field**, whoever put him there, beaten or not: 45 m (`AB_BOSS`, `AbKeepR`, `NwAt` in `ambush.h`; such places are not even chosen, `g_ab_no`) |
| `hud_count.h` | `[Spawns]` | counts the extra enemies in the "Enemy base" objective, also while the base is a Dark Realm |
| `force_lock.h` | `[ForceLock]` | one move at a time; a running grab is never cancelled |
| `entrance_test.h` | `Nioh3EnemyAI_dev.ini` `[Spawns] TestEntrance` | developer test: a spawned enemy makes the game's own wave entrance |
| `ini_sec.h` | | the live settings: the ini is read once on a thread, the tick takes the values from memory |
| `dev_ini.h` | `Nioh3EnemyAI_dev.ini` | switches for testing; the file is not shipped |

## Rules that must stay

- Allies, neutrals and mission actors are never touched.
- Yokai bosses keep their own moves; nothing is forced on them. Mages and alchemists choose their own moves too.
- Extra enemies come from the game's original groups only, never from an enemy this mod added and never from a revenant.
- No extra enemies in Demon scrolls, on the Battlefield of Carnage or in a Training / Boss Match session. If the Demon scroll flag cannot be found, all spawning is off.
- None in the dojo either (`ai/dojo.h`): its nine missions, the lessons and free training. Two of its rooms belong to Edo Castle; the missions of the castle keep their adds.

A bow or gun move (motions 20000-23999) is forced only on somebody whose hands hold that weapon now (`SlNoGun`): the soldiers of one move file share all of its acts. Every forced move goes through `RxForce`, which refuses an enemy who has not noticed the player (`RxAware`, the game's own check), one inside a grab, a dying one, mages and
alchemists. Companions and neutrals run the stock group code. A base's conquest waits for the extra enemies of that base only (area id).

## Attack turns and movement

- **Turns** (`slots.h`, no game code in it): three enemies attack at once, four in a fight of eight or more. A turn starts when an enemy may attack (he still walks in) and
  ends with his last hit, when he is hit, or when he cannot reach you in time. Two attacks never arrive within `GapMs`. The moment a turn is free the best ready enemy is
  called: his countdown is set to 0. Forced attacks need a turn too. Shots from range and one grab come on top; mages and alchemists keep their own pace.
- **Who holds a gun or a bow, or puts a weapon away, is left alone** (`SlGun`, `SL_STOW`, `SlNoGun`, since 2027-01-01): while he aims, draws or stows nothing but a move of the same weapon can be started. Before that a skeleton swung the cannon like a sword and fell over while it changed weapons.
- **Hooks**: the game's "may he attack" question (`2757A8` / `A83D4` in the RVA list) and its countdown. An enemy who wants to attack without a turn has his wish taken back
  the way the game does it.
- **Movement** (`steer.h` plans, `steer_tick.h` acts): the enemies walk with the game's own `MoveToTarget` and path search. When their behaviour tree sends them to you, the
  target is a point beside or behind you instead; when the tree gives them nothing to do, the mod asks for the walk itself, after the game's own "must not act" check.
  Never steered: shooters, casters, companions, flyers, yokai bosses in their own fight, whoever stands on another level or attacks. A point must be on walkable ground.
- **While you cannot be hit** for 0.25 s without a break (a grapple, a finisher) no attack starts: the question is answered with no, a standing wish is taken back, forced moves are
  refused. The state comes from the game's own hit handler and damage test. A dodge is shorter, so the end of a dodge can still be punished. A running attack is not touched. A finishing move or a throw of
  yours (acts 1600-19FF, `IfLong`) counts from its first moment. Mages and alchemists wait too (`h_ga_veto`), and a human in the middle of a string ends it at the next seam with a step back (`breakoff.h`).
- **Break off**: when one attack of a string ends and the next begins, a human enemy looks where you are. More than `BreakOffCm` away and not coming nearer: he goes over to an attack
  that covers the distance, or dashes at you. Not for shooters, casters, grabs, an enemy in his second wind, or yokai. `AggressionHumanBoss` (180) applies to humans with a boss bar, on top of `AggressionHuman`; with tempo and pressure the countdown runs 10 times as fast at the most.
- When you run, enemies who only run after you get no turn; the ones nearest to your way get in front of you.
- The log says what happened every 10 s: `SLOTS` (how many attacked at once) and `FLANK` (who walked where, and why not).

## Roles

Every enemy has a role: Presser, Breaker, Anchor, Skirmisher, Ranged, Disruptor, Swarmer, Zoner, Support, Setup or Magnet. Yokai have one fixed role per
type (`roles_data_gen.h`, by move file); humans and skeletons take what the group lacks. `kRoKey` holds the characters whose build decides instead of their
move file: the small Jailer Oni and the grown Gaki. An enemy with a boss bar has no role.

- **In a fight** a squad rule picks somebody whose role fits it: quick pokes go to Pressers, Skirmishers and Swarmers, heavy and delayed attacks to Anchors,
  Breakers and Zoners, grabs to the Breaker, stepping out of a loop to a Skirmisher. How often is `[Roles] Lean...`, by size of the fight. Nobody waits for a role:
  if none of them can do it, the nearest enemy with a move for his distance does.
- **In the spawns** the adds bring what the group lacks. Four classes count (presser, skirmisher / swarmer, control, core = anchor / breaker; `elite_role_gen.h`),
  and a missing core comes first.
- `SQF_RANGEDROLE` = shoots first, the one the others cover. `SQF_NOCAP` = his shots need no attack turn. Human bosses have only the second one: their move
  files hold the bows of every human, but they are no archers.

## Who gets extra enemies

- **Groups**: camps (30 m) and pockets (25 m) of `elites_gen.h`. From `EL_POCKET_PAIRS` on they are pairs and single enemies (`tools/add_uncovered_groups.py`): adds, never a human boss.
- **On no list**: a living enemy that no camp (30 m) or pocket (25 m) reaches gets a pocket at the place the game put him (his row of the placement table, `[actor+F8]`, which must carry his own
  placement id). Not in or near a boss arena, not for a crucible wave, not for characters of the deny list. `FOUND` in the log. No code can name such a group; in a world its adds come from the seed and its place (`SdLocal`).
- **Adds** are decided when the group has stopped growing for 0.7 s (`EL_SETTLE`), 25 to 85 m from you, or at once when it is first seen closer. They do not wait for the human boss rule
  (two humans, decided by 40 m). Every group gets some (`AddChancePct` 100): three in the open field, one more for five enemies and more, one more in half of the groups of two and more (`AddExtraPct`), never more than five (`AddMax`); in a mission one less each. Beside a planned ambush two.
- **Not all over the world either** (`SdGlut`): the kinds the game itself has most of around a group (the group and everybody within 110 m), and those the seed has used often within 120 m, make way for others.
- **Who had no place before the fight joins it** (`ElJoin`): 1.5 s after his group has noticed you or died, one every 0.9 s; who has a fixed place comes there: a yokai rises, a man gets 6 s to appear while you look elsewhere. Without one, or when you stand within 18 m of it, he comes 24 m behind your picture, yokai and men alike (`ElJoinAt`, `ElJoinSpot`, 2027-01-01): never nearer than 18 m (15 m after six spots that did not do), 30 m where you look. Before, they stood 5 to 16 m from you. Later waves of an ambush still come close. Log: `JOIN`.
- **One event per group**: a group that got adds speaks for 20 m around it (30 until 2026-12-28: on the maps after the first one every second group got nothing), one whose roll failed for 15 m. A boss still counts for 40 m.
- **Who comes** (`spawn_plan.h`): the plan says what the group lacks (a leader, somebody quick, somebody who controls ...), the family says who of those belongs there. Nine families (`kPlFam`: Water, Undead, Fire, Ice,
  Oni, Mountain, Parade, Vermin, Made), plus the pairs the game itself makes at least twice as often as chance (`kPlMate`), both from `tools/gen_spawn_seed.py`.
  **Readable** (`PL_LIM`, `PlSeen`, `PlMore`): three kinds at most, the group's own counted (at most as many as can stand there at once, `SdSize`). Every yokai has a tier for how dangerous he is in a fight, set by hand (`kPlTier`: main threat,
  dangerous pair, support, filler). An event brings the job nobody does there yet; a pair fighter comes in twos; fillers only behind others. About a fifth of the adds are more of the game's own (`PL_COPY`, `PlCopy`), but nobody there is
  plenty of; a group that has three kinds itself gets two more of them. Gaki, Thorned Gaki and Gaki Chief are one look, with a third of the usual weight.
- **Bases** (`ThemedBases`): the reinforcements are one garrison. Human bases: one of the ten of `kPlBand` that fits the soldiers there (Takeda Fort, Ninja Hideout, Black Company ..); yokai bases: the lair of the family most of
  them belong to, with one fixed kind for each class (`PlLair`, `PlCast`). The number `PlReq.theme` (`SdTheme`) comes from the region seed and the first camp of the base, so all its camps and every rest give the same one.
- **Formations** (`PlForm`, `PlAngles`): worked out from who comes, never stored: a caster (or a yokai who fights from behind) with two men 4 m in front of him; a wall of shells, knights or the dead across your way (the front is used from 60 m on: nearer nobody may appear there); a hunting pack
  12 m wide; all others by class. The plan is no longer moved to the nearest known ground, and the search takes the plan itself first (`g_sc_form`, `scatter.h`).
- **One place for everybody** (`fixed_place.h`, `fixed_tick.h`): for every group that a code answers (the master world, world codes, the greater Crucibles) the places are worked out from things that never change: where the
  game itself puts its enemies (position, height and heading of all 7379, `fixed_nat_gen.h`), who comes, and the ground. The ground is followed from there cell by cell (1.5 m), the formation is fitted on it (`ground_fit.h`),
  who does not fit gets the nearest good cell: no edge, room for his body, a view, not on a roof. He looks where the game's enemies round him and the nearest shrine say, turned to the nearest side with 8 m of open view. Groups within
  110 m of you are done ahead, 0.6 ms a frame (2.5 ms for a group that waits). The answer goes to `Nioh3EnemyAI_places.tsv`; the key holds the group, who comes and `FX_VER` (raise it when the search changes). Where you are counts only
  for when he may appear (`ElHomeMay`). Random spawns, and groups beside a boss (`boss_limit.h`), keep the search below; they are turned away from walls too (`FxTurn`).
- **On the ground** (`ground_fit.h`, `ElFitTick`): a formation is fitted before the first one of it comes, one place a frame, with the game's stage line test: height, a way on foot, slope, room for his body (`PlBody`, sizes estimated), nobody
  there; a way between those who belong together. Not all fit: it is turned, drawn in, tried round the enemies of the group; else everybody looks for himself (`scatter.h`). Test: `ground_fit_test.c`.
- **Where they belong** (`region.h`): every kind has a smooth field over the map, two layers (its family in stretches of about 420 m, the kind itself 350 m), strong in some places and missing in others, no borders. All
  picks, the plan and the recipe are weighted with it (`PlReq.rw`), a kind the game puts near by counts extra, and an ambush prefers the fights whose enemies live there (`AbFit`). So a kind that joins one
  group is met again within 250 m in 68 % of the cases, and the cast changes one by one on the way (`region_test.c` measures it over 10 worlds). The fields come from the world code, without one from a number per session: a stretch keeps its face when you rest.
- **Nobody twice after a short load** (2027-01-02, `load_keep.h`): a warp on the same map can leave the new bosses, their company and the groups on empty ground standing, and the next one came beside the old one (two Tsuchigumo). They are written down in the first frame of a load and removed in its last one, before anybody new is called: the same actor, handle and character only.
- **The nearest first, everywhere** (2027-01-01): groups are decided (`ElNearest`, camps and pockets in one list), places are looked for (`FxNext`), formations are tested (`ElFitTick`), enemies are ordered from the game and loaded ahead (`ElTick`, `ElAhead`), those who were left without a place join (`ElJoin`), and the groups on empty ground and the added bosses come (`EgTick`, `FbTick`) in the order of the distance to you. Only an ambush that has begun goes before.
- **Where and when they appear** (`popin.h`): the game builds its own enemies 48 to 60 m from you, some kinds at 74 or 87 m. Ours need 50 m, or 40 m and 80 degrees off the picture, or 30 m and something between (eight lines,
  from your head and the camera). The plan is moved away from you by up to 22 m, to the far side of the group, and the way there is walked with the line test (`ScTrace`). If that spot is too far from the plan, from everybody of the group, or beside a shrine, the spot straight behind a living one of them is taken (`ElPlanWith`). Never within 25 m of a shrine or of the place where you rested or
  arrived. Until then he waits, and joins the fight when his group knows about you (above). Is the group dead (`ElGroupDead`) and you are more than 45 m away, or stands it at a shrine, the spawn is dropped. The same for reinforcements, human bosses and Biwas; not for ambushes. In missions and battle scrolls 0.7 of these distances. Log: `ADD chr N: .. m from you, far / outside of the picture / hidden`.
  He stands within 22 m of one of the game's own enemies of his group, or he waits (`ElWithOwn`); while the game has put the group away because you are far off, within 22 m of his planned place.
- **One place, one allowance** (`EL_FA_MAX`, `ElFieldRoom`): at most 8 of ours alive within 50 m of a field group, all neighbours together; a group where that is full still gets one. The dead do not count. In a world code the
  neighbours that come first in the list count. A single enemy gets no brute on top.
- **Never on a roof** (`scatter.h` `ScIsle`): the walkable patch round a spot is followed cell by cell. Solid ground (no other floor within 15 m under it) must belong to it; a roof, a tower or a boulder has none, a bridge or a wall walk leads to some.
  Found a roof, ours are looked for on the ground below it (`ElRoofAt`). An ambush does not start while you stand on one.
- **They look like part of the group** (`ElFace`): who has a fixed place has a fixed heading with it; anybody else looks where the enemy of the game next to him looks, never at a wall; if one of them has noticed you, at you.
- **Their HP** (`ElStrTick`, `AddHpFit`): an enemy made without a placement lacks the factor 0.85 that the game's ordinary field enemies have, so ours had 18 % more HP. 1.5 s after the last one of an event stands they get the
  factor of the weakest of the game's own within 50 m; never more than they had. Ambushes, Biwa and human bosses keep theirs.
- **Bases**: a camp is a base only on the map where the game counts its enemies as one (`kElBaseMap`, `ElAreaOn`): the maps share coordinates. A base the list does not know is
  recognised by the area id of its living enemies (`HcBaseAt`). Reinforcements always come: three quarters of the enemies there (`ReinforcePct`), 3 to 7 for each camp, 9 for camps within 40 m of each other; they count in the objective label and hold back the conquest. Are only ours left, they are told where you are. Also one of ours who still waits for his place holds the base (`BxTick`); after 30 s without anybody near he stays away.
- **The count of a base** (`hud_count.h`): ours are added to the game's killed / total. One of ours is a kill only when he has no HP left and died in a fight with you (`HcYours`: he had noticed you, or you were within 45 m and he did
  not fall); no living enemy for a moment is nothing, and who dies without you has his place in the log (`died without you at`). The total stays the same from the first step in to the last kill: who still waits for his place counts already (`HcPending`),
  and who is gone without you (the game clears the place a moment after a rest; a fall) comes back to his place, three times at the most until the next rest or load (`HcBack`, log `comes back to his place`). Who you killed stays dead until then. After a rest, death or load the label is written again.
- **A base is won** once, when the last of its enemies falls. While ours live the game's conquest is kept (`AREADONE vetoed`). A rest, a death or a load throws it away (`BxLost`), and before it is carried out the game's own count is asked (`BxPendWon`): a full base is never taken.
- **Log of a base**: `BASE area N: a of b know about you` in the log = how fast a base notices you.
- **Dark Realms**: 16 of the 20 belong to a base (table `[[48F1630]+640]`: +4 realm, +D8 area id) and keep its count. While the realm is up the game's refresh of a base refuses (`BUSY`), and the kill handler takes another one, `(realm, area)`; `HcRefresh`
  does the same, so the label follows ours there too. The other four have no count in the game and are purified when their source dies.
- **Lesser crucibles and other wave fights** (`crucible.h`, `crucible_gen.h`): a placement row carries the number of its fight (+1A) and of the wave in it (+1C). `gen_crucible_waves.py` lists all 233 waves of the game with their enemies and their
  place; `SdWaves` makes from the seed who comes with each: two, or three beside half of the waves of three and more, the best of 48 tries, no recipe twice in one fight.
  **The 31 lesser crucibles are written by hand** (`crucible_hand.h`: fight, wave, one to three names, the idea; the log shows the idea). Edit that file, not a generated one. `CwHandKey` picks the character: the one the wave has already, else the
  strongest of the name. The other wave fights (scrolls, missions), and crucibles of another world without `KeepFixed`, are rolled by the rules above and keep to one family for the whole fight (`CwTheme`, `PlReq.gaunt`).
  Random spawns without `KeepFixed`: the same, from a seed of its own for every visit (`CrPlan`, on a worker thread; with `PersistSpawns` one for the session). Log: `planned for this visit`.
  The table alone decides, not what the player does: a crucible that was cleared once comes with a second set of rows (bit 0x800 of +8 instead of 0x400, often one wave more), and both sets are the same waves here. 0.9 s after the last one of a wave
  has come, ours rise beside it with the wave entrance; at most 6 live there at a time, and who has no room comes as soon as there is some. They never hold up the next wave. Eight seconds without anybody and then wave 1: the fight begins anew.
  A boss with a bar brings nobody. Log: `CRUCIBLE fight`. In the open field an enemy of a wave belongs to no camp (`ElWaveOf`), or the first wave would have the adds of the camp as well; in a mission those count into the six.
- **Jailer Oni** (`jailer.h`): 576 of the game's 693 placements get somebody else, the same for everybody: all outside the story's Crucibles, and 103 of the 158 you can meet in them, chosen by hand (`tools/jailer_crucibles.tsv`; who stays is not in it, nor are 33 that only online Expeditions have). Edo Castle's own missions and the training room are left alone. The character in the row (+4) and in the list of placements (+28) is changed
  while nobody stands there; id, base, wave and realm stay. Put back when the overhaul goes off or somebody joins. Log: `JAILER ONI`.
- **Who joins a mixed group** (`SdHum`): a mage alone among yokai, or twice as many yokai as humans = yokai join; soldiers join soldiers.
- **The dead** (`RxDead` in `reactions.h`): a body with 0 HP is nobody: no role, no turn, not counted among those who fight. So are the bodies the game places for looting (its item tables).
- **Which placements count as enemies** (`tools/gen_spawn_seed.py`): names of events, friends and NPCs are left out, but `REAL` lets the ones through that fight: the Soranaki part of the last mission, the Mikatagahara mission, those round a
  Scampuss, those who roll barrels and rocks. 7379 of 9018 placements; the rest are friends, crows, NPCs, bosses, cutscenes, duels, co-op only and the Battlefield of Carnage.
- **A load** (`ElLoadKeep` in `elite.h`): the game does not free every actor of ours at a load. Whoever was ours before and still stands after it goes through the game's own despawn; then all handles are forgotten.
- **The greater Crucibles** of the story (`SdCruTab`: 8 placement tables, Hamamatsu, Mikatagahara, the palace of Heian, Honnoji, Gosho, Edo Castle at the end, Dokanyama, the last one of DLC 2) are **written by hand** (`greater_hand.h`, run by
  `greater.h`). A place there belongs to one enemy of the game (his placement number): his spot and his floor. It lives while somebody lives whom the game placed within 14 m of it and 4.5 m above or below (`GhNear`), wherever he walks. Everything about it is
  asked for that floor (`GhFor`, `g_pp_st`): the ground, the shrine, the bed; there is no "ground below the roof". Camps, pockets and found groups add nobody (`SdPrime0`, `ElPkHere`), no ambush (`AbForbid` 14), no lone-enemy trap. The same in the mission
  of the same name (same table) and in later playthroughs (more enemies of the game, names with `_H` and `_HARD`, in the same table). Only with the master world or `KeepFixed`; otherwise the plan of that world, one or two a group (`SdCruTrim`).
  Beside a boss of the game nothing of this counts: the old groups there keep the number of `boss_limit.h` (`GhAtBoss`), and no place lies within 50 m of one. The wave fights in there are in `crucible_hand.h`. Rules: `greater_test.c`.
- **Everybody has his own place** (`persist.h` `PsHomeOf`; queue mark `hm`, set by `ElHomeGate` before `boss_limit.h` looks): looked for once, as if you came from the shrine of the group (`PpView`), your own position does not count, and nobody else gets it. From then on he comes back exactly there, until the
  game is closed. He appears 50 m away, or hidden, as everybody (`popin.h`), and besides (`PpMayHome`) 25 m away while a load has just ended, or after 2 s 20 m outside of the picture or 15 m hidden. Bad ground = the place is forgotten. With `RandomSpawns` and without
  `PersistSpawns` nobody has one. Log: `ADD chr N: .. his own place`. Before 2026-12-29 the place was new at every visit: 13 m from the last one on average, up to 65 m.
- **The world** (`spawn_seed_game.h`): `SD_MASTER` (code WJDJ-AXXK-THXT, chosen by `tools/master_seed.c`) decides every group, boss and ambush unless the player asks for random spawns or another world. `KeepFixed`: missions, battle scrolls, crucibles and bases
  stay as in the master world all the same (`SdSeedAt`). **The adds of the master world are written by hand** (`world_hand.h`, one row a group: table, group, up to six characters, the idea; `WhPut` in `SdWorld`, plan `PL_HAND`, the log says the idea):
  from a book of 828 scenes (whom the game put there, who comes) and a cast for each of 94 stretches of the world. Elites, and which groups get anybody at all, come from the seed as before. Rules: `world_hand_test.c`. Rows may be changed by hand; after new groups in the tables a group
  without a row gets what the rules roll. Those rules make every other world, and below them the master world: a recipe or a garrison wherever one fits (`SD_SIG_MAS`, `SD_RC_MAS`, the same recipe again after 150 m instead of 300),
  each group the best of 12 tries, in every other world the yokai the best of 4 (`SdWorth`: three kinds at most, different jobs, few fillers, not the recipe that is everywhere): 55 % of its groups are designed ones, 68 different ones (every other world: about 21 %); 99 % of the yokai groups show three kinds or fewer with
  ours, 23 % of those adds are more of the game's own, 4 % gaki, 7 % fillers. Last look at every yokai group (`PlMix`): never three of one name of ours but for the small ones of a recipe, and somebody who is a threat, theirs or ours; a base that shows three kinds already gets three more at the most. A mission's groups always get the extra one. After a change of rules or lists: raise `SD_VER`, run `master_seed.c`, put the best seed in (the master world: only if its elites and ambushes may move), update the number in `spawn_seed_test.c`.
- **Late arrivals** are off for normal groups (`LateWavePct = 0`; waves are kept for the ambushes). When on, in that share of the events in the field, never in a base: the big one of the event, a ninja squad, or two more of a kind that comes anyway stay away until half of
  the group and its adds are dead. Then yokai rise 6 to 7 m from you and humans run in from 20 m behind you. Yokai play start action 588 of their own move file, the entrance of the Demon scroll waves; humans have none.
  `LATE` lines in the log. Decided with the event, remembered by Persist, part of a spawn code.
- **Biwa Boku-boku**: 2 red graves within 10 m, 15 % and 10 % more per extra grave (4 graves 35 %, 5 45 %, 6 55 %), 65 % from 7 on. Decided once you are within 145 m, asked for within 90 m: he needs some seconds and may not appear nearer than 50 m.

## Ledges

`ledge.h` (pure, `tests/ai/ledge_test.c`), `ledge_tick.h`, `[Ledge] Enable`. How the game walks (function 15B540, "MoveToTarget"):

- Both on the walkable map: he follows the path search, corner by corner. One of you off the map (a rock, the lip of a step): no path, straight at you (brain `+1401` or the check 3D6B14). Each time one of you crosses
  the edge of the map the two change over; that is the pacing in front of a step.
- He presses jump (virtual button 0x3E) by himself only after pushing against something for 60 frames, then not again for 240 (`brain +158C`); after 30 when the next corner is 1.5 m higher. 94 of 97 move files of
  the enemies have moves on that button (0x73A, 0x73B, 0x898, 0x4Exx); Sentry, Oni-bi and Biwa have none. Links of the map (jump down here) exist, with their own rules (15B3C4).
- More than 180 AI frames off the map: he walks back to where he last stood on it (`+1934`, `+1920`).

What the mod adds: an enemy who wants to come to you and stands still for 0.8 s, paces, comes no nearer for 0.6 s while you are 45 cm or more above or below, or pushes against something, gets the ground between you looked at
(every 50 cm, 14 m at the most, one enemy per 100 ms). A step up to 2 m, down to 3.2 m, or something knee-high, with no wall, hole or water: he walks straight at you with the game's own walk (its flag `+1401` set for the
call only) and presses the game's jump button at the edge. 2.6 s and a little more for a far step; if it did not work he is left alone for 2 to 8 s. You may move meanwhile: after 3 m the ground to your new place is looked at, and he goes on if there is still a step (8 s in all). You may be in the air: the ground
below you counts. Whoever stands in water himself may walk through it (also in "Stuck on things"). Never shooters, casters, companions, flyers, bosses, nor anybody who has not noticed you.
`LEDGE` lines in the log say why, which step, and whether he got over it.

## Stuck on things

`unstick.h` (pure, `tests/ai/unstick_test.c`), `unstick_tick.h`, `[Unstick] Enable, RangeM`. The game never goes round an obstacle its walkable map does not know: it presses jump after 60 frames of pushing and
starts his AI afresh after 120, and he picks the same way again. Here, for every enemy within `RangeM` (30 m), in a fight or not:

- **Stuck** = the game sends him somewhere and he pushes (contact sensor, 15 frames or 6 looks in a row), or he stands (0.8 s) or paces with something in his way. `ledge.h` comes first: a step is jumped.
- **The way round** = A* on the ground round him with the game's line test: cells of 60 cm, 6.6 m each way; no way: again with 38 cm. Other enemies count as obstacles. At most 90 line tests a frame, one search
  at a time. He has got round when he is nearer to where he wanted to go and has 2.5 m of open ground before him. He walks it on the game's own walk (brain +1401 = straight, position 6 = our point).
- **What the line test does not see** (some doors, others) is learned: a bar across his way where he pushes, wider each time, forgotten after 15 s. Only when he really pushes there: while he still turns (more than 50 degrees off his nose) or has not set out, nothing is learned (`UsNotYet`, 2 s at the most).
- **No way**: without the learned bars, then without the other enemies (he queues); on the way: once more with the last bar only, and if only others close it he keeps his way and waits behind them. Still none: he does not push for 1 to 5 s; at once again when it opens or he wants to go elsewhere.
- **Beside you** (2.6 m) he counts as stuck only when something stands between you, or when he pushes against something that is neither you nor another enemy (`UsBy`): a fence, a rope between posts.
- Not for bosses, flyers and rollers, nor in an entrance. `UNSTICK` lines in the log.
- Times here and at ledges are play time (`AiPlay`, `ai_host.h`): a frame that hangs counts 0.1 s.

## What enemies see, and how long they stay on you

`pursuit.h` (pure, `tests/ai/pursuit_test.c`), `pursuit_tick.h`, `[Pursuit]`. The game (6B223E95):

- **Sight**: a table of 71 rows (`brain +193C` = his row). Nearly half of all placed enemies: 15 m, 80 degrees to each side at 4 m narrowing to 55, 25 degrees up, 30 down. 18 % see only 5 to 10 m, 9 % 28 to 33 m; one row in six
  has no limit and sees all round (mostly crucibles). One ray every 15 AI frames checks for walls. Within about 16 m he has you at once. Every enemy senses alone: there is no alarm from one to the other.
- **Forgetting** (`20D004`): 11 s after he last saw you, 17 s at 10 m, at once beyond 33 m. Then he walks home. While the countdown at `selector +570` runs he forgets nothing (the game sets 10 s when you hit him).
- **Sent home while he sees you**: a territory (placement `+60`, 10 to 70 m, about one open-field enemy in five; function `20F368`), and both of you more than 10 m from his place for 10 s (`brain +1538`).
- `selector +3B0` > 0: he is made to forget you (he fled, you left a crucible).

What the mod does, four times a second, for ordinary enemies:

- **After you** = he knows you, you are within 15 m and nothing is between you (an ambush: from its first moment). Then `+570` is kept at two seconds, `+1538` at zero, and his territory is 20 m larger. It ends when he has not seen you
  for `HoldSec` (25), you are more than `RangeM` (45) away, he is more than `HomeM` (70) from where it began, or you are within 15 m of a shrine; from then on the game's own rules. **In a mission or a battle scroll it never ends**: no time, distance, home or shrine; who loses you is told again, and
  the game may not put him away while you run (character +8D8, his own range, 150 m). There he also notices you from 20 m.
- **Notices you** when you run (2.5 m/s and more) in front of him within `NoticeM` (12), up to 75 degrees off his nose (85 within 4 m) and 45 degrees up or down, nothing between you, at three looks (0.5 s; one that fails in between does not matter). Slowly, or behind him: only the game's own
  eyes. The game's stealth factor of your gear and arts shortens the distance.
- **Hears a fight** (`HearFight`): a friend within 8 m has fought you for 1.2 s, you are within 18 m, fewer than four are on you. One after the other, 0.5 to 2 s later. Whom the game refuses three times (a mount has no eyes of its own) is left alone for 30 s. Nobody is woken while you are dead.
- **Nobody stands beside your fight and watches** (`PqBeside`, 2027-01-01): you fight somebody, and another one is within 10 m of you (3.5 m up or down): he joins, one every 250 ms, whatever his eyes, his post in a base, your stealth or how many are on you.
- **An enemy base comes one section at a time** (`BaseSection` = 6, 0 = off; `base_sections.h` pure, `tests/ai/base_sections_test.c`; `base_tick.h`). The game has no alarm for a base: one noise reaches the next man, who makes the next noise, and with ours in it a yard has twice as many ears.
  Now the first who notices you and the nearest to him within 22 m, on his floor, at most one human boss among them, are a section. Its men are told one every 0.8 s, while fewer than six know about you. The others are **not called**: they hear nothing (the game's `20F348`, how far he hears,
  answers 0) and do not follow a fight beside them, unless you are within 10 m. **Their eyes are never touched**: run on into their sight, or hit one, and he joins, whatever the number. One man of the section left: the next one, round him. Nobody knows about you for 6 s: over, everybody hears again.
  Also over at a rest, death or load, 20 s after you left the base, and with the overhaul off. One of ours who still waits for his place joins such a fight only when there is room. Log: `BASE section 1 of area N: 6 come .., 15 stay at their posts`.
- Never: bosses (health bar or boss move file, for good once seen), the never-touch files, somebody in his wave entrance, whoever the game makes forget. Rows without sight or with unlimited sight are not touched, so far-away packs
  behave as in the game.

`PURSUIT` lines in the log say who let go and why, and who noticed you and why.

## Severing Spin

`spin_punish.h` knows the move by its animation (5513) and the skill word of the action row (+0xDC, AC06). The first part (act 0x6334, after a deflect 0x63F6) ends at frame 48, always after 660 ms; the rest is 0x63DA, where the
controller's frame counter (+0x78) starts at 0 again: animation frame = counter + 48. At frame 28 to 38 it has a contact hit without damage that stuns for 0.67 s and reaches 4.7 m (24 spins of a log, 2026-12-26); it deflects until frame 48; the
blows come at 98, 108 and 118 and reach 4.9 m; he is free again at frame 140. **Being hit does not mean being stopped**: of 35 hits he took inside a spin, whatever came first up to frame 80 cost him HP and he spun on (13 of 14), whatever came first
from frame 81 on threw him out of it (13 of 13, the lightest too); after an early hit, later ones up to frame 95 did not stop him either (5 of 5). How hard a move pushes made no difference. While a swing that starts now would still land in the deflect, nobody starts one (`g_if_safe`). Each enemy who is free, in this order:

0. the leap (`SpLeap`): his own step back, carried on until he is 5.5 m away (body +170 / +178, an extra way for the next step through the game's own collision; the way is tested with the line test first, up to 75 degrees to a side). Before the contact hit, and again
   before the blow if he has walked back in. `LeapPct` (50) of them at the first spin, `LeapAgainPct` (100) at every other one he has seen within 12 s, then also out of the stun of the spin before. Without a step of his own, or with no way out, the rest of this list counts;
1. from the second spin on, one of two and up to half of a bigger group: a shot, throw or spit of his own from outside (`SpShotOf`). It hurts from frame 49 on;
2. **the stab** (`SpStabOf`, `SpStabNow`): the first one lands at frame 82, the others 4 frames apart, none before 81 and none after 95 (1.21 to 1.43 s after the button). A fast poke that is no bite and no latch (word +14 of the hit record; those did not
   stop him), begun so that it lands there; he is carried up to you on the way (`SpIn`, 26 cm in 1/60 s at the most, the way tested), nearer than before (1.3 m for somebody of our size, `SpAtOf`), from further than 6.5 m after a dash of his own.
   The first spin: `ChancePct`, two, three of four and more. From the second one on: for certain, two, three of three and more, four of five and more. **One of them a spin with a big attack** (`SpBigOf`): a heavy one of his own whose first hit comes
   36 frames or later, no grab, shot or burst attack; from 5.6 m he may begin it before the swing that stuns, nearer only after it (frame 40). None that fits: a quick one. 102 of 137 kinds with a fast poke have one;
3. within 2.3 m at the start and not leaping: a dodge out of the contact hit (`SpDuckNow`, `DodgePct`); within 4.5 m right before the blow: a dodge (`SpDodgeNow`);
4. after the last blow, or when the player ends the move himself: a fast poke, carried up to him, that lands when the blade has passed (`SpLateNow`). **Broken off** (`SpCutShort`: a seal,
   act 0x28B4 / 0x28FD, a crouch 0x6D4 to 0x6D7, or anything else before frame 138, when nobody leaves it by himself): nobody swings for 0.32 s, for it may be the next deflect; no spin by then = they answer at once. In a series of spins that he cuts short
   (`cuts`), nobody begins a swing between frame 84 and 128, and the stabs come in the gap of every spin. Shots are held so that they arrive at frame 82 or later.

They do not deflect it: a raise forced against a martial art crashed the game in its hit code (`deflect_ai.h`, 2026-12-05).
No attack turn is needed for these. `RepeatPct` more on every chance for each spin he has seen in the last 12 s. Not: who is in a hit reaction, on the floor, out of Ki, in a move of his own, a mage, or a boss with a deflect or evade of his own.
Log: `SPINPUNISH`, one line at the end of each spin, `BIG 0x..` / `stab 0x..` for every one who swings, `you cut it short at frame N (act .., a seal / a crouch / something else)`; `Log = 1`: `SPINTRACE`, every change of act of everybody within 9 m, and the HP the player lost.

## Tornado Edge

`axe_loop.h` knows it by the skill word (+0xDC, DD8A) and the animations 5310 (start), 5311 (loop), 5312 (end). The usual start begins at frame 40 of its animation with the armour already on, first hit at 66 (0.62 s); the stronger one (act 0x63FD) begins at 0 and has
no armour for 0.44 s. The loop has armour all the time and no end of its own. End: blades at 16 to 32, armour to 34, free at 40. Armour does not take damage away. A long spin is one attack, so the answers to repetition do not see it.
With the leap, the carry and the pokes of `spin_punish.h`: they leave it (`AlOut`), shoot into it (`SpShotOf`, each every 1.6 s, 0.35 s apart), begin no swing for `HoldMs` unless a boss with his bar is there, hit the stronger start before its armour, and when it ends they
land at frame 40, 44, 48 (`AlLand`: the first when the blades are over, the others when he may act again); broken off = at once. The reach hangs on the weapon and is in no table: `ReachCm`, then learnt from whoever it hits (`AlReach`). Mad Spinner (hits to 50, armour and free at 65) and Windmill (45, 87) are in the same table `kAl` (`Others` 0 = not).
Log: `LOOPPUNISH`, one line at the end of each spin with the furthest hit.

What protects the player in a move: the 16 slots at +40 of its row are events (id, frame, length); ids below 10000 are rows of 0xD0 bytes in the same file, 10000 and more in the shared file A92F3103. Byte +7: 1 = cannot be damaged, D = the same except hit type 4; word +54 = 14A: armour.

## What each enemy has seen (`seen.h`)

There is no shared memory. An enemy remembers a use of a martial art if he was within `[ReadPunish] ObserveCm` (12 m) and had noticed you when it began; whoever joins later knows nothing of it. `seen.h` is pure (`tests/ai/seen_test.c`),
`seen_tick.h` runs before everybody who asks (`SeTick`). An art and its variants (II, Fire ..) are one, a use is all its acts and is kept from its END. Kept: 7 s for `[AreaPunish]` and `[ReadPunish]`, 12 s for Severing Spin, Tornado
Edge, Mad Spinner and Windmill. An enemy is his body and his handle, so a new one at the same address starts empty. Weapon attacks are kept the same way (`hit`).
Moves that another mod has put into the player's move table are ordinary martial arts here, one key for each act (`SeAdded`, `SeArt`): they are told by an act number the game itself does not use (over 64B1, the last act of the weapons), and their
first hit is read from the running game. Nothing is asked of another mod: without added moves this never happens. Log: `SEEN act .. is not one of the game's own moves`. The deflect of human bosses (`deflect_ai.h`) has its own 7 s history.

## Narrow places (`lane.h`)

The spots of `steer.h` lie in the wall in a corridor. Every 0.1 s three of 24 ways out from where you stand are looked at (stage line test at chest height and the ground, 13.5 m far). At most 10 open ones = narrow (up to about 5 m between two
walls, a bridge, a corner); neighbouring ways form a lane, one on each side of you in a corridor. `LnPlan`: in each lane two at the most press you at 3.3 m (three in a wide corner, one in a very thin gap), whoever attacks counts; the others stand
in rows 2.9 m apart, each row in the gaps of the one before, and move up. A lane that bends or ends before somebody's row: he stays about where he is. Shooters and support move as they like. `blk` (slots.h): a man with others between him and
you takes no attack turn while somebody else has one. Fights of fewer than three: as before. Log: `NARROW a tight place`.

## Scream (`scream.h`)

A scream is a hit with reaction 0x64 (hit row +0x14): Ubume 4E30 to 4E32 and 4E4B to 4E4D, Yamabiko 4E57 and 4E69 (the mermaid has one, too: not used). If your hit reaction begins while one of these acts hurts and she is within 4.6 m, it holds
you. `DelayMs` (180) later the nearest free one who has a move for his distance hits you, front line before the others; if nobody has, the nearest is called. Not when somebody is swinging at you already, at most once in `RestMs` (6 s), never in a
run of the Roguelike. Log: `SCREAM it holds you`.

## Area arts: free once (`[AreaPunish]`)

`area_punish.h` (pure, `tests/ai/area_punish_test.c`), `area_tick.h` (after `AlTick`), data `area_moves_gen.h` by `tools/gen_area_moves.py` from the move files: for all 402 martial arts of the player the acts, the first and last frame that
hurts, the frame an act begins at and its armour (event type 14A). An act is found by its skill word (+0xDC) and its number.

- **Which**: the arts whose description in the game speaks of enemies around you, a wide circle, a large area, a shockwave or spinning, and that can be begun on the ground at any time. Spear: Twisting Spear, Cull the Herd, Tornado. Dual swords:
  Windstorm. Axe: Rumbling Earth, Bear's Bane, Spirit Storm, Spinning Split. Odachi: Ground Sweeper, Groundquake, Stone Volley. Switchglaive: Empty Retribution, Windswept, Whirling Blade, Arc of Chaos, Sickle Spin. Hoko and shield: Shield
  Boomerang. Ninja sword: Crossing Slice. Kusarigama: Whirlwind, Spinfall, Blade Spin, Renegade Dragon. Tonfa: Wild Lions. Hatchets: Deadly Spiral, Dual Hawks, Spinning Crab. Splitstaff: Unruly Revolution, Shapeshift Strike, Wrapping Flail,
  Dancing Drill. Talons: Bloody Vortex, Whirling Tiger. With their variants (II, Fire ..). Left out: answers to a parry (Slashing Gale, Spirit Wind), landings (Cascading Wave, Falling Moon), what needs a preparation first (Blue Moon, Sword of
  Celerity, Heavenly Wind), flurries at one man. Severing Spin, Tornado Edge, Mad Spinner and Windmill have their own answer. `Free` in the ini takes names off the list.
- **When**: whoever has seen a use of the art answers at every other one within `WindowMs` (7 s, from the end of the last one); each use starts the seven seconds anew, but not one that was stopped before its first hit (`SeDrop`). A chain without an end counts as repeated from its third swing on. Nobody
  moves in the first 0.2 s. With fewer than three enemies (`GC_CROWD`) who know about you the art is read like any other: after `[ReadPunish] RepeatMin` (3) uses.
- **What**: two at the most (`GC_STABS`) stab you out of the wind-up, begun so that they land outside your armour and before your first hit; the others leave its way (5.5 m, to the side of one that goes straight ahead) before it hits; a shot is fired as long as it
  lasts; when the last hit has passed up to four are back and hit you. The stunned, the fallen and those out of Ki do nothing.
- Log: `AREAPUNISH <art> is over after ..`, one line for each use; `martial art N has hit 3 enemies at once and is on no list` = a candidate.

## Ambushes

Fights of the mod's own on empty ground of the open field, in two to five waves (70 of them, `wave_show.h`; humans and yokai may mix there).

- **Ambushes first.** After every load, rest, death or warp the places are chosen before any group decides about added enemies (`AbChoose`, called by `AbTick` or by the first group that rolls).
  `ambush_zones_gen.h` lists 1373 places somebody can walk to, on five maps (`tools/gen_ambush_zones.py`: pickups, plants, routes and enemies of the game, and the ground between them). A random
  choice, `AmbushApartM` (70 m, 60 in Bakumatsu, `AbApart`; `AmbushSpaceM` 40 until 2027-01-01) between two and at most `AmbushMax200` (14) within 200 m, takes as many as fit, so every part of a map has its share.
- **Groups make room** (`AbThin`): a group within `AmbushThinM` (40 m) of a chosen place gets one added enemy, or two where the game itself has only one or two (`SdThinN`, by the tables; `SdThinCut`: the first of the plan and a partner for him), and half the chance of a field boss.
  Bases are not touched. The same with a world code and Persist.
- **By place, never by time.** An ambush catches you within `AmbushReachM` (120 m) of its place, at the first good ground you walk on. Standing still never starts anything. `AmbushApartM` between two, from where the last one began and from where it ended, and 10 s after its end (`AB_REST`). A place where one began before in this world starts there again without a test of the ground (`sure`): within 20 m of it, if no living enemy is within 8 m.
- **Seeds**: in a world (the master world or a code) the armed places, the traps and the fight of each come from the seed and are the same after every rest (`AbSeeded`, `AbSeedFight`). With random spawns there is a new set each time the game deals its
  enemies anew; with "Same random spawns all session" one for the session. `set %08X` in the log: the same number in two logs = the same ambushes.
- **Lone enemies are traps** (`solo.h`, `solo_tick.h`): `solo_spots_gen.h` lists 43 weak enemies who stand all alone (at most 1800 HP, nobody of the same table within 25 m, level ground;
  `tools/gen_solo_spots.py`). After every rest `AmbushSoloPct` of them are chosen, before the other places; other ambushes keep 80 m away. *Bait*: he stands there, and the ambush comes when he notices
  you, when you hit him or walk up to him. *Empty spot* (`AmbushEmptyPct` of them, never a Kappa): he is switched off before you can see him (70 m away, or 35 m and out of the picture, or 45 m and built by the game this very moment), and it comes when
  you walk to his place. The switch is the game's own: the actor's "active" byte (+860, `Character::SetActiveFlag`); he is out of the picture, the physics and the AI, still in every list, and on again at
  the next rest, when the overhaul goes off or in a session. `RxAliveRead` says no for him, so nothing of the mod counts him. A group within 30 m gets no added enemies (`AbSolo`: rolls, Persist, world
  codes). For an empty spot the ground there is tested while you are still far away, as for any ambush (4 of 8 ways); without it he is bait. For bait only the ground round you counts, when it starts. Nobody else within 25 m; no shrine, NPC,
  base, boss or arena. The game builds him only when you are 48 to 87 m away, so the ground is looked
  at from 100 m on at the place of the table, and he is waited for until you are 45 m from it. Is nobody there even then (the state of the map has him not), the place is an empty spot all the same. Company or a forbidden place: he stays an
  ordinary enemy, his neighbours get their adds, and the ordinary places that had made room for him (`AB_ROOM`) are armed again. Log: `AMBUSH lone`.
- **What stops it**: a living enemy within `AmbushEnemyM` (25 m), or one within 60 m who has noticed you. Only the living count, so a camp you have cleared is ambush ground, 25 m from where the last fight
  held it back. `kAbKeep` (radii cut by `AbKeepR`): 22 m around every shrine, 25 m around a lesser crucible, 32 m around the camps of a base, 45 m around every boss of the open field (the game's, the swapped and the added ones) and every NPC the game places; 30 m around
  the arenas; and any NPC who stands within 45 m right now (`NpcTalk`). The first wave stands up to 15 m from you, so none is nearer than 30 m to an NPC. Bad ground: no direction of 8 open for 12 m (a corridor or a bridge will do since 2026-12-28, a road with one way open since 2027-01-01; there they stand behind one another), more than 3 m of height, a wall or a drop where the camera looks, more than
  40 cm of water (the game's own water height, `5EDF40`). 35 m around the place where you last rested or arrived. A mission, a scroll or a session,
  and also when the mission number or the Demon scroll flag cannot be read. All of it is `AbForbid`; it is asked again during the fight: a mission or scroll ends it, a later wave waits until you are away from the place.
- **The first wave stands in front of the camera**, yokai 7 to 14 m away, humans 15 and 17 m, everybody within half a second: 60 m before an armed zone its fight is loaded (`enemy_preload` of the summon service), and each
  spot is found by straight walks from where you are at that moment, a little ahead if you run (`ElFront`, `ScFrontStep`). When you are under the open sky, no spot under a bridge, a roof or
  in a hole under the hill (`ScUnder`). No signal of ours: the entrance of the yokai is the only one (`cue.h` has a drum and a red flash, off). The later waves: yokai rise close to you, humans run in from behind, never built nearer than 11 m, or 16 m inside the picture (`ElAmbMay`). The clock of the waves stands still while a menu is open.
- **They know you at once** (`WsWake`, `RxWake`): everybody of an ambush is told about you from his first frame with the game's own function for scripted ambushes (109E080, behind `Character::SetAwareFlg`), without his
  "who is there" reaction, and again if he loses you within 40 m. The attack turns then call them like everybody else. `WAVES <who> knows you after N ms` in the log.
- **The next wave** comes when the last one is half dead (or dead, or the first enemy is hurt enough) and in most fights after 10 to 40 s anyway (`sec`), so waves overlap. Never more than 7 of a fight live at once (`WS_LIVE`): a wave waits for room. `WS_BOSS` in the table = one of the human field bosses, under the same rule of 3 within 100 m.
- **The end**: you rest (`rest.h`), a load, 60 m away from everybody for 8 s, or the game takes everybody away while they live. Then no further wave comes.
- **Every fight comes complete**, also where nearly everybody is dead: see "More enemies than placements" below. What sort comes is drawn first (`WsSort`): 40 % humans alone, 35 % humans and yokai, 25 % yokai alone; then one of that sort whose enemies live there (`AbFit`), and all of a sort come once before one repeats. Between two fights built round Kappa (`WsKappa`) lie at least 10 others; with a world code only every fourth place may have one. Log: `AMBUSH`, `WAVES`.

**A rest has no load screen**: the game takes every enemy away when the kneeling action (0x2332, at a new shrine 0x2788 right after 0x5A8) begins and deals its own anew. `rest.h` watches that action; the
groups, the queue, the ambushes, the second winds and a running wave fight all start over then (`RestNew`). Nothing is decided for 2.5 s (the old enemies still stand there), and whoever of ours the game left
standing is removed after 1.2 s (`AiSpawnSweep`). That includes one of ours who has turned into another character meanwhile (a Rebel Member into a Yoki, a Gaki that has grown): the game gives the new body the
same handle, and +AB98 (behind the enemy flag) keeps the character he began as (`AiOurs`). Nothing else counts as a rest. A live count that jumps is no sign: they walk back into the circle. Nor are enemies of the game that are gone alive:
it puts them away at the edge of its range, also in the middle of a fight (until 2026-12-24 that made us remove our own, twice). A load is seen in its first frame. A spawn that waits for its ground stays queued when you walk away, and goes when its group starts over.

**Somebody is below the ground** (`clip.h`, `clip_tick.h`, 4 times a second, everybody of ours within 90 m, at any time): no ground under him and some over his head; or his feet 60 cm and more in it; or, just come,
2 m and more under his place with ground over his head. He is taken away and comes again (`CLIP`, `elite.h` ElFell): a yokai with the wave entrance at his place in the group, or 6.5 m from you when he knew about you;
humans have no entrance and run in from 20 m behind you, or come out of your sight when nobody knew about you. No ground for that within 10 s: the ordinary way. An elite keeps his kind and HP setting.

**Somebody falls through the floor** (6 m below his spot within 3 s): once again, then another enemy of his kind takes his place (`PlInstead`); in an ambush at once.

**Somebody has no place yet** (height 0 while the spot asked for is higher than 6 m): the game made him, but has not put him anywhere. Seen with three ninjas only (168877 claws, 317568 tonfa, 268122 cestus), nearly always more
than 50 m away; that is no fall. He gets 2 s (`EnPlace`, `enemies_calc.h`). Then he is taken away, another enemy of his kind comes at once on the same spot, and his kind is not asked for beyond 45 m again in this session (`ElSlow`).
`Nioh3Bosses.log`: `has its place now` / `still no place in the world`.

**Who decides what a group is**: quest NPCs and summoned helpers (`npc_keys_gen.h`, from `deny_keys.h`) are no members. Where the game itself mixes humans and yokai, the larger half decides.

## What it costs

The tick runs on the game thread, every frame. Rules that keep it cheap:

- Walk the characters with `RxNear` (living enemies within so many cm) unless you need all of them. The list, "is he a living enemy" and the distances are read once per frame (`RxFrame`); somebody
  far away is not read again before he could be near. The game's AI runs on another thread than the tick (the log says so: `FLANK threads`), so the hooks may only read what the tick has published:
  they do not use these caches, and `RxFileOf` outside of the tick only returns the move file that is known already (`RxFileSeen`), it never works one out.
- No file access on the game thread: the log, the ini and the learned moves have threads of their own.
- The game's line test costs about 3 us. A search for a spawn spot runs over some frames (`ScStart` / `ScStep`), the ground check of an ambush half a direction a frame.
- Ask the cheap questions (distance) before the dear ones (whose move file, is he ours).

## Same extras all session (PersistSpawns)

Off (default): a rest or a load (death, warp, save) clears every group and it is rolled again. On: the group gets the same extra enemies again.
A group that got no adds rolls them again; "no human boss" stays. A decision has two parts, the adds and the human bosses, and is stored per map, mission and group (camp or pocket). It is
always stored, so ticking the box keeps what the groups have at that moment. Things to know:

- a part that was never rolled stays open: a group first seen from closer than `EliteMinM` gets no boss that visit and may still roll one later;
- a camp and a pocket within 40 m are one group for the bosses (30 m for the adds); a neighbour's memory that does not fit the group is ignored; the camps of one base answer for themselves, and the boss and reinforcement limits count
  remembered enemies that do not stand yet;
- without a load, a group is placed again only after you were over 150 m away for `EliteResetS`, and whoever is still alive is not placed twice;
- a group that looks different while it loads in (yokai instead of humans) gets 10 s, then nothing for that visit;
- the places stay too (see "Everybody has his own place"). The Biwa Boku-boku at graves keeps its answer too, as long as the graves are there.

## Spawn codes

Two kinds of text a player can send to somebody else. Both are entered in the same row ("Enter A Code") and need the same map data on both sides.

- **World code** (`W1TZ-0N2Q-RBRY`: W, map version, 40 bits, 2 check characters) with "Use a world code" on: it decides every group of every mission, the DLCs
  included. `SdWorld` makes all answers at once on a worker thread (about 25 ms) from the seed and from what the game itself places at each group
  (`spawn_seed_gen.h`), never from who happens to stand there. The limits (3 bosses in 100 m, 2 bosses and 5 reinforcements per base) are applied in that pass, in
  a fixed order, so the order of visiting does not matter. The chances are fixed in the code; the ini's do not count.
- **Encounter code** (`E13H-42H4-61RZ-X`: E, format, group, placement table, kind, enemies, 2 check characters): that one group always gets these enemies, all
  others stay as they are, seeded or random. Up to 16 at once. `Recent1..5` hold the codes of the last groups that got something.
  A code that starts with E2 also holds late arrivals; without them it keeps the E1 form.

How it plugs in: `SdPrime` writes the answer into the group's record of `persist.h` before `PsPlay` looks there, so placing, limits, base hold and the counter are one path.

- The placement table is found from the living natives' placement ids ([actor+4]); each id is in exactly one table. A group where humans and yokai are both placed
  has two answers; the human one counts while one of its own humans lives, wherever he walked to.
- A group none of whose own enemies are loaded waits, 6 s at the most, then it rolls as without a code; one the game leaves empty in this mission gets nothing, one that is in no table is
  answered from the group alone.
- `NewWorldCode` swaps to a different world; the code before it stays in `PrevWorldCode`.
- A change of code or switch counts from the next load on; groups that were placed already stay.
- Not in a code: graves, revenants, everything enemies do, and the exact spots.
- A code can only name types the mod adds itself (`kSdType`); anything else is refused.
- No DLC, master world: the same world, only the missing enemies are replaced, place for place. First by the same enemy of the base game (`WhSame`), else by the one written for his place in the second table (`kWhB` in `world_hand.h`, `WhOwn`; lesser Crucibles `kCwHandB`, `CwOwn`). Whoever owns both DLCs sees no difference. Everywhere else a DLC enemy that does not load is replaced by a base game one from the area (`SdStandIn`).
- `kSdType` and `kSdTable` are append-only: their positions are inside encounter codes. A change that makes a world code give other enemies needs a higher
  `SD_VER`; `spawn_seed_test.c` fails until that is done.

## What it takes from others

| From | For | When it is missing |
|---|---|---|
| Combat | the boss list (which enemies must never be forced) and the hit callbacks | the overhaul stays off |
| Bosses, service `summon` v2 | building, tracking and removing extra enemies | no extra enemies |
| Bosses, service `bosses` | the bosses behind that list, setting an enemy's HP | the overhaul stays off |
| GameState | loading state | no extra enemies |
| Menu, service `overlay` | the pulse (layer 6) | no pulse |

Training is not needed, and no key of another mod is read. A boss of the game is no mode: the Training tool borrows him as its slot and says "session" for as long as he is loaded (`AiNative` lets that pass; until 2026-12-29 it switched all our spawns off for the land around him). "A mode is on" (`AiSession`) comes from tools only: the "session" service of Trips
(`mod/shared/abi/session_abi.h`: a practice or a mode that says so, a trip, a run), the bosses the Bosses tool holds, and the Combat tool's run and difficulty.
A mode says it with `N3SessionHold` (`mod/common/session_hold.h`). Without Trips there are no extra enemies at all, and one log line says so.

`summon` v2 is new with this mod (`mod/shared/abi/summon_abi.h`, code in `mod/tools/bosses/enemies_*.h`): one queue of regular enemies for
every mod that wants them. An enemy made there is not a boss: it is in no boss list and has no HP bar. The tool picks an owner placement,
holds the resources until the last actor is gone, and can watch for a fall through the floor.
A spawned enemy takes the team of its owner placement. The service prefers owners on a hostile team, lends any other owner the enemy team for the
call, and for 3 s puts an enemy that still stands on the player's or a neutral team on the enemy team (`TeamEnforce`).

**More enemies than placements** (`N3_SUMMON_CAP_MANY`, `EnOwnerDecide` in `enemies_calc.h`, `ErCreate` in `enemies_game.h`). Each free living placement takes one enemy. With none free the tool asks for the
enemy without an owner, under a number of its own, so a whole fight fits anywhere. (The branch this mod came from put several on one placement instead.)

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
3. `gen_adds_all.py`, `gen_base_roles.py` (needs the roles from step 1), `gen_arena_zones.py`
4. `gen_chara_files.py`, `add_grab_init_files.py`
5. `add_uncovered_groups.py`: groups no camp or pocket reaches, and which camp is a base on which map
6. `gen_spawn_seed.py`: it reads the lists above and keeps the order of its own old ones
7. `gen_jailer_swap.py` (needs the types of step 6), then `gen_spawn_seed.py` once more (it counts who really stands there), `gen_crucible_waves.py`, `gen_spin_break.py` (after `gen_fast_poke.py`), `gen_burst_acts.py`, then `master_seed.c` if `SD_VER` was raised

`dlc_gen.h`, `elite_kind_gen.h`, `elite_types_gen.h`, `elites_gen.h`, `grab_exempt_gen.h` and `harmless_gen.h` have no script here; their first lines say where they come from.
