# The Return object

What the player walks up to when a fight in an arena is over, and the page it opens. It belongs to the Trips tool. No player mod owns it.

## Who did what before (lines at 61b8f86db)

| Case | Object placed by | The game's "This will end the mission" box | Page |
|---|---|---|---|
| Boss Match (mission trip), Picture Scroll | nobody: the game's own clear object | `mod/bossrush/one/rm_endbox.cpp` (EndMissionConfirmOpen, EndMissionScriptBox), installed at `rm_start.cpp:134`; owner `rm_again.cpp:219`, `:228` | Boss Matches: `rm_menu.cpp:309`, rows `rm_menu_rows.cpp:104` |
| Boss Practice, Train here, arena sessions | Training: `training_gate.h:83` (spawn), `:402` (tick), `:446` (zone), `:137` (use) | Training: `training_dialogs.h`, six hooks installed in `training_pump.h:306-334` | Training: `training/menu/tr_pages.h:134` |
| Boss Rush | Training: `training_rush_flow.h` clear / defeat, through `training_gate.h:115`. **Training off: no object at all** | Training, as above | Training's page; "Fight again" handed over through Trips `again_*` |
| Training's own mission trips | nobody: the game's own | Training, `training_gate.h:19` decides | Training |
| Empty scroll arenas | nobody | not blocked: leaving is the game's own return (`trips_scroll_game.h` `SgLeaveAsk`) | none. Not changed |

## Now

| What | Where |
|---|---|
| Settings, object, floor, button zone, take-over, way home when nobody holds it | `mod/tools/trips/trips_gate.h` |
| The six hooks on the game's own boxes | `mod/tools/trips/trips_gate_box.h` |
| Which enemies are there, taking it out of the world | `mod/tools/trips/trips_gate_foe.h` |
| Who holds it, when it may stand (pure) | `mod/tools/trips/trips_gate_calc.h`; zone `trips_gate_zone.h`, floor `trips_gate_ground.h` |
| The service | `mod/shared/abi/trips_abi.h` version 14 and later: `gate_hold`, `gate_drop`, `gate_used` |
| Training: when and where, its page | `mod/training/training_gate.h` `GateTick`, `mod/training/menu/tr_pages.h` `ShowReturn` |
| Boss Matches: only the end of its mission | `mod/bossrush/one/rm_endbox.cpp` `EndBoxTick` |
| Boss Rush and Roguelike's Boss run: hold it while the end of a run is on | `mod/common/boss_run/bossrush_gate.h`, page `uRushReturn` in `mod/common/boss_run/menu/boss_rush_menu.h` |

**Why Trips and not a tool of its own.** Trips has the arena trip, the way home, "Fight again" and the game tick. A second tool would need all of them from
Trips. The three boss mods use Trips already, so no new link appears.

**The page stays the mod's.** The plan was that a mod hands over rows. The pages have rows only their mod can draw (level rules, practice rows), so a mod
names its page instead, the tool opens it and `gate_used()` tells the mod to show it.

**One press, no holding.** The hold is the game's: each interaction has a "hold input type" and 2251A78 turns it into 15, 120 or 75 sixtieths of a second
(the clear gadget has 75). There is no type for a plain press. `trips_gate_press.h` answers 1 at our object, and at any clear gadget while a mod has the end of
the mission, and keeps the game's own time everywhere else. While a page is up, a load or a way home has begun or a fight runs it answers "never", and it goes
on doing so until the button was up once. So a button held from before starts nothing. The menu takes no row for 0.4 s after such a page has opened.

## Using it from a mod

Every tick while it is yours: fill `N3GateReq` (size, flags, owner, page) and call `gate_hold`. Two kinds: `N3GATE_F_OBJECT` (the tool places the object)
and `N3GATE_F_MISSION` (nothing is placed, the end of that mission opens your page). When `gate_used(owner)` returns 1, show your page. Call
`gate_drop` when you are done. If you simply stop calling, it ends after 3 s of game ticks. The first holder has it, the next one takes over the object that stands.

A player is never kept by it: with no holder the game's own box works. At an object of ours that still stands, using it takes the player home. If no menu can
show the page, an object takes the player home and a mission end shows the game's own box.

Settings: Training's `[Return] ReturnGate*` as before. Without Training the tool reads the same names, with the same defaults, from its own ini. No key moved.

## Never while an enemy is there

With a living enemy in the arena there is no object: no model, no prompt, no page. If one appears while it stands (Fight again, the next wave, a summoned boss,
the next fight of a Boss Rush) it goes at once and its page closes. Return and Fight again stay in the menu.

| Question | Answer |
|---|---|
| Who counts | every character of another team than the player's with health of its own, within 30 m and 8 m up or down of the object's place |
| Who does not | helpers and spirits (the player's team), enemies farther away, scenery |
| Boss hidden, dying or between two forms | the mod that holds the object says `N3GATE_F_FIGHT` and a running Boss Rush counts too. A body counts for 8 s at most |
| When it comes back | 2.5 s after the last enemy, 8 s if its body still lies there |
| After Fight again | not before the new enemy was there and is dead, or 20 s passed without one |
| The list of characters cannot be read | hidden only while the mod or the Boss Rush says that a fight runs |

The tool calls the game's own delete, the one its scripts use for a mission's objects. Object, model and prompt are gone at once and the game clears its references.
It is found by its bytes (`trips_gate_patterns_test.py`: 2.02, 3.00.01 and 3.00.02). While the game walks its list of objects the tool waits for the next frame.
Until 12-24 the tool only set a byte in the object's row. That byte means "gone at the next reset of the area" and our object is made with it set, so nothing went away.
If that code is not found, the model stays and does nothing.

**The game makes one object per id.** While one still stands (a new round in the same arena has no load) it ignores the second creation and says nothing.
So after each creation the tool reads back where the object really is (`mod/common/placed_object.h`) and looks for the player there. Until 12-24 it looked
at the new place, and from the second round on the game's own box could open instead of our page. If the old one stands in another arena, the next id is used.

`ReturnGateAlways` and `N3GATE_F_CALM` have no effect any more: Boss Practice has no object beside a boss that stands still either.

Limit: a living enemy of the map within 30 m, even behind a wall, keeps the object away. The log names it.

Test in the game (not done yet):

| # | Do | Must be seen | Log of the Trips tool |
|---|---|---|---|
| G | Boss Practice, start a fight | no object during it, model gone within a frame or two if one stood there | `GATE: no Return object now: an enemy is there`, `out of the world after ... ms` |
| H | Win | the object comes once the body is gone, 8 s at the latest | `GATE: no enemy left near`, `spawned for Training` |
| I | At the object, page open, summon a boss | page closes, object gone | as G |
| J | Fight again on its page | object gone before the boss is there | `no Return object now: Fight again` |
| K | Boss Rush with a boss of two forms, and one with helpers | none between the forms or the fights; a spirit of yours does not keep it away | |
| L | Stand in it when it goes | the player can move and attack | |

Watch for `the Return object is still drawn`: then the game did not take the model out.

## Light blue when it is ours

`mod/tools/trips/trips_gate_color.h`. The glow is made of effects that the object's own script starts: 65950 and 65952 while it stands, 65954 when it is
used. Each effect names the object it belongs to, so only the effects of the object we placed get our colour. Every effect has its own copy of its data.
Nothing shared is written, so nothing has to be put back, and the game's own mission clear objects never change.

Our colour is a factor, so two kinds of parts of 65952 need more:

- A picture with a colour of its own (a rainbow, a golden glow, brown moths) turns green or brown. The part gets a grey picture of the same effect. This is
  done only if the effect uses exactly the pictures we know, otherwise the log says so and they stay.
- A part drawn by subtraction takes our colour out of the scene and leaves dark red. It gets the opposite colour, so what stays is ours.

- Setting: `Nioh3Trips.ini` `[Return] ReturnObjectColor = 7FD4FF`, `0` = the game's own colour. Read at the start of the game. No menu row.
- Combat Colors has its hook on the game's effect setup itself. Trips redirects the three calls that lead there, so the two share no address and need nothing
  from each other. Shared code: `mod/common/effect_source.h`, `effect_tint.h`, `effect_paint.h`.
- Not coloured: the model itself. If a game version does not have the code, the object keeps the game's colour and the log says so once.
- An object of the game that stands at that id already keeps its look, also when a mod uses it.

Test in the game (not done yet):

| # | Do | Must be seen | Log of the Trips tool |
|---|---|---|---|
| P | Win a Boss Practice or Boss Rush fight, look at the object | light blue glow, as bright as before | `GATE colour: ready (3 of 3 places)`, `effect 65950 of the Return object: n of n parts in our colour` |
| Q | Stand next to it for a minute | it stays light blue, also in the middle: nothing green, nothing red | `3 parts with a coloured picture have a grey one now, 1 parts take light away`, no `parts keep the game's colour` |
| R | Use it, then Fight again | the flash is light blue too, and so is the next object | a line for effect 65954 |
| S | A normal mission or Boss Match, look at its own end object | the game's own colour, also in an arena where ours stood | no `GATE colour: effect` line |
| T | P with Combat Colors on, slash with an outline and a colour | both as set, outlines still there | |

## Fight again

One service, `fight_again(owner, why)` of the Trips tool. Every way in asks it: the Return pages, the menu, the hotkey and command, the retry after a death or a
win. The tool waits for a running load, lets go of the Return object, fills the player up and starts the fight. Pressed twice is once.

| What | Where |
|---|---|
| The steps (pure) and the service | `mod/tools/trips/trips_again_calc.h`, `trips_again.h` |
| What comes back | `trips_refill.h`; elixirs and ammo `trips_items.h` |
| Where the game's own functions for it are (byte patterns), the rules for items | `mod/common/player_refill_calc.h`, `player_items_calc.h` |
| Training: end of a round, start of the next | `training_session.h` `TrainAgainClose`, `TrainAgainStart`; `TrainRetry` only asks |
| Boss Rush, Boss Matches: start their own fight when `again_take()` says so | `bossrush_driver.h`; `rm_again.cpp` `AgainTripsTick` |

| | Training | Boss Rush, a new run | Boss Matches (mission load) |
|---|---|---|---|
| Health, Ki, ailments, buffs | yes | yes | yes, by the game, then once more by us |
| Ninjutsu uses, soul core uses | yes | yes | yes |
| Elixirs, ammo | yes | yes | yes, by the game up to its free number (and its storehouse setting), then by us |
| Amrita gauge | up to the value at the start of the fight | the same | the same |
| Arts Proficiency | never touched | never touched | never touched |

Inside a run of Boss Rush nothing comes back. Online nothing comes back.

**Combo Trials** use the same refill through `try_begin`, `try_again`, `try_end` (version 15). Differences:

- The Amrita gauge goes to exactly what it was when the trial began, up or down. So every try starts the same.
- The trial has its own start and its own elixir and ammo numbers. The fight around it keeps its numbers.
- "Refill everything on each try" off: nothing comes back. No Trips tool, an older one, or nothing found on the game version: nothing
  comes back, and the log says why. Combo Trials has no refill code of its own.
- A buff that was on before the trial (a talisman) is gone after the first mistake: the game's own recovery takes buffs away too, and nothing puts one back.

**Every place that starts something again for the player**

| Place | Refill |
|---|---|
| Return object and Return pages, menu, hotkey, command | the service, `fight_again` |
| Training and Boss Practice: retry, instant retry after a death or a win, a boss that got stuck | the service, `fight_again` |
| Training, Reset fight | the service, `refill_now` |
| Boss Match, also a Picture Scroll boss | the game at the mission load, then the service |
| Boss Rush, new run or Fight again | the service, `refill` |
| Combo Trials, each try | the service, `try_again` |
| Boss Rush, from one boss to the next, a stuck fight | none, the rules of the run |
| A lost round in Training or Boss Rush (boss away, player back at his place) | the service, `refill_parts`, health only: no new fight yet, Fight again brings the rest |
| Infinite health puts him back after a fall | the service, `refill_parts`, health only: the same fight goes on |
| Dojo page | the enemies only. A Dojo mission is started again by the game, which fills the player up |
| Empty scroll arenas | no "again" there. Going in is a mission start, the game fills the player up |
| Without the Trips tool | nothing: no mod has refill code of its own |

**Elixirs and ammo.** Back to the number at the first try of this fight or run, or to the number the game gives for free at a shrine, whichever is higher. Never over
the carry limit. They go in with the game's own add function. The storehouse, darts, powders and every other item are not touched, and no save is asked for.
An item is left alone until the next fight, with a line in the log, when more than 3 went at once (sold, stored, thrown away), when it stands on another line of the
bag, when its limit changed, or when another save is loaded. The numbers are kept in memory only: after a crash only the game's free number comes back.
On 3.00 a mode with its own elixir turns the item part off while it runs.

Not covered: up to 3 pieces of an item put away by hand in the middle of a fight look like used ones and come back.

A piece that is not found on a game version is off, and the rest works. The log says at the start what was found (`REFILL: found`).

Test in the game (not done yet):

| # | Do | Must be seen | Log of the Trips tool |
|---|---|---|---|
| A | Training: use elixirs, arrows, ninjutsu, a soul core, then Fight again | all back | `FIGHT AGAIN: Training`, `REFILL (...)`, `REFILL items (...): 0x5E7 3 -> 8` |
| B | The same after a death, and with the hotkey | the same | the same |
| C | Boss Rush: use things on boss 1 | nothing back at boss 2 | no `REFILL` line |
| D | Boss Rush, end or death, Fight again | all back | `FIGHT AGAIN: BossRush`, `REFILL (BossRush: again)` |
| E | Boss Match, Fight again directly, and through the shrine | all back 3 s after the load | `REFILL (BossMatches: again)` |
| F | After A, look at the storehouse and the other items | as before | |
| M | Combo Trial with a half full Amrita and Arts gauge; use elixir, ninjutsu, soul core, then a mistake | all back at once, both gauges as at the first try | `REFILL (ComboTrials: the next try)` |
| N | The same with "Refill everything on each try" off | nothing back | no such line |
| O | Training, Reset fight after using things | all back | `REFILL (Training: again)`; Training: `refill by the Trips tool 1` |

## What differs for the player

- Boss Rush without Training has a Return object now (4 s after the run's end).
- After a run the page is Boss Rush's: Fight again, Return to where I was. Training's practice rows are not on it.
- An object whose mod was switched off takes the player home. Before, the game's own box opened there.

## Test in the game (not done yet)

Log lines are from the Trips tool's log unless a mod is named. First, in every start: six lines `hook ... ok (Return object)`.

| # | Do | Must be seen | Log |
|---|---|---|---|
| 1 | Boss Practice in an arena, win, walk to the object, press the button once, no holding | Training's Return page | `GATE (...): clear gadget id ... spawned for Training`, `GATE zone: press at the Return object ... -> the page of Training (2)` |
| 2 | On that page: Fight again; next time Return to where I was | new round; home | Training: `Training menu: 'Fight again'` |
| 3 | Boss Match, win, use the game's end object | Boss Matches' page, not the game's box | `the page of BossMatches opens instead of the game's box`; Boss Matches: `end gate used: our page opens` |
| 4 | The same with a Picture Scroll | as 3 | as 3 |
| 5 | Boss Rush of two bosses, clear it, Training on | object after the card, Boss Rush's page | `spawned for BossRush`; Boss Rush: `Return object: it stands`, `the tab opens on the Return page` |
| 6 | Fight again there | the run starts over, no page at the old object | Boss Rush: `Fight again: the run starts over` |
| 7 | Boss Rush, die in it | as 5, and Return takes you home | as 5 |
| 8 | 5 and 7 with Training off, then with Boss Matches off too | the same | as 5 |
| 9 | After 5, switch Boss Rush off, use the object | Training on: Training's page. Training off: straight home | `Training has the Return object now (was BossRush)` or `the Return object is nobody's any more` |
| 10 | Boss Matches off during a match, win | the game's own box, Yes leaves the mission | no `BossMatches` line at the end |
| 11 | End a run from the menu, Training off, stay in the arena | object after a few seconds | as 5 |

Run 1, 3, 5 and 8 on both 2.02 and 3.00.02.

## Boss Rush pieces still in Training

In `mod/training/training_rush_flow.h` unless named:

- the rush session (`g_rf.session`, `sessionNext`, `RushSessionTake`), taken in `training_session.h`
- a lost fight: `RushLost`, `RushDefeatTick` (fade, boss away, heal) and the loss counter Boss Rush reads through Trips
- a cleared run: `RushClearTick`
- the health watch and the `RUSHTRACE` lines
- the arena boss kept away while Training is attached, and the branches for a rush in `training_session.h`, `training_spawn.h` and `trips_fill.h`

With Training off, Trips has its own simpler versions (`trips_rush.h`). Moving the session means making those the only ones.
