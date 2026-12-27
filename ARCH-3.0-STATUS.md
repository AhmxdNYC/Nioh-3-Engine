# arch-3.0: the current state of our work

This branch shows where the mod pack is going, so mods can be matched to it. **It is not a release.** Match and convert your mod against it, and open pull requests against `arch-3.0`. Every update here is one commit.

State of this snapshot: all mods load in the real game on **3.01.01** (Steam, one PC). A short check in the game passed: weapon display, a Boss Rush fight, a boss run, a Roguelike start and leave, save and load. Every offline test that ran passes (the one of the built updater program was not run). Not played yet: a Roguelike room fight and the new Enemy AI fights. Not tested: online play, and what a player without the DLCs sees.

New since the last snapshot:

- **Game version 3.01.01**: every place the mods look for is found again. A few fields of game structures moved in this update (Stone of Penance, the enemy role, an attack timer, the behaviour Training reads); the mods now read those offsets from the game's own code (`mod/common/game_field.h`).
- **Engine Fix, patches S1 and AWK**: their new code carried one version's data distance, so on 2.02, 3.00.01 and 3.01.01 they pointed at a wrong address. The address now comes from the game's own instruction, and a test checks all patches of this kind on four versions (`run_new_code_targets_test.py`).
- **Enemy AI**: the work on `enemy-ai-3.0` up to 99a888358 is in, as one commit under its author's name. The function it looks for was found on 3.01.01 by that branch.
- **Combat Flow**: the third weapon shows in the game's own weapon display, as a third diamond, and works in the mod arenas. It waits where the player does not have his own weapons (Roguelike, lessons) and online.
- **Boss Rush** finds the game's save call by its place, also when another mod hooked it first.
- **Outfits** says in the game when a game update turned outfit parts off.
- **Boss Rush, dying in a fight**: it no longer costs Amrita (`mod/bossrush/one/rm_amrita.cpp`; checked in the game), and the player gets everything back before the next try, also health a boss had locked (`retry_refill_calc.h`; tested outside the game only). Outside Boss Rush the game's own rule stays.

## What changed in the Enemy AI overhaul

- Ambushes and extra enemies are made by the shared summon service (`mod/tools/bosses`, version 4). The two ideas behind it, enemies that know you at once and characters held loaded, come from the pull request.
- It no longer reads Training's keys. The Trips tool's `session` service says that a mode is on, without naming a mod.
- It keeps out of a boss that has a difficulty of its own (Boss Rush, One boss, the Boss run). In a Roguelike run the enemies think with it, but it adds no extra enemies, ambushes or second wind.
- Six struct offsets have a new second place in the code, so they are confirmed on 2.02, 3.00.01 and 3.00.02.
- The menu tab has a few rows; the rest is on an Advanced page.

`docs/engineer/ENEMY-AI.md` describes all of it.

## Safe to match now

- One folder per mod with its own `manifest.ini`, settings file and log. Look at `mod/weather` (small) or `mod/stylemeter`.
- Find game code by byte pattern, never by a fixed address or game version.
- Every mod writes a log with a start line: `mod/shared/start_line.h`.
- Read and write only your own settings and files. Keep working when any other mod is off or missing.
- Shared things come from the tools in `mod/tools`, named in the manifest with `Uses=`. Shortcuts and the controller come from `mod/tools/input`.
- A mod that depends on another mod directly needs a person's approval. Ask for a shared tool first.
- The link check runs in every mod's `build.bat`: a mod with an undeclared link does not build.
