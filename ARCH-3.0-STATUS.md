# arch-3.0: the current state of our work

This branch shows where the mod pack is going, so mods can be matched to it. **It is not a release.** Match and convert your mod against it, and open pull requests against `arch-3.0`. Every update here is one commit.

State of this snapshot: it runs in the real game (Steam 3.00.02, one PC), all 30 mods load, and short checks of Roguelike, Boss Rush and arena changes passed. Not tested: online play, and what a player without the DLCs sees. Some of the newest parts have only been tested outside the game, and a few checks of the test that switches every mod on and off still fail.

New since the last snapshot:

- **Roguelike** (`mod/roguelike`): Embers and upgrades that stay between runs, a shop between the rooms, drops at the room's level, soul cores, Guardian Spirits and skills in a run, a stronger start, easier first rooms and plainer texts. A run may change maps and may start inside a mission.
- **Moves box**: a small panel with your martial arts and their inputs during a run.
- **DLC checks**: bosses, enemies and arenas of a DLC need that DLC.
- **Trips** (`mod/tools/trips`): the screen stays dark until the new arena is loaded, and the camera arrives with the player.
- **One reset tool** for every page, and codes to share looks, trials, runs, HUD layouts and settings.
- **Latest fixes**: a new Roguelike run after a death starts away from where you died, and nothing takes health outside a fight. The way home keeps your own start point (tested outside the game only).
- **Combat Colors**: the Guardian Spirit attack has its own colour.
- **Mod Forge**: Enable all, Disable all and Reset all mods.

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
