# arch-3.0: the current state of our work

This branch shows where the mod pack is going, so mods can be matched to it. **It is not a release.** Match and convert your mod against it, and open pull requests against `arch-3.0`. Every update here is one commit.

State of this snapshot: it starts in the real game (Steam 3.00.02, one PC), all mods load, and it was fine for the first minutes in the field. Not tested: online play. Some of the newest parts have only been tested outside the game.

New since the last snapshot:

- **Enemy AI overhaul** by Hennadiy1 (pull request #359, up to `fe17bf2f4`), brought into `mod/enemyai`. What changed against the pull request is listed below.
- **Public v2.0.29** by Zack7214, ported: every boss reachable, the boss move lists and the instant reset.
- **Roguelike** (`mod/roguelike`): a full run until you die, or a boss run. Its normal rooms use the 48 wave fights from the Enemy AI overhaul.
- **One boss** (`mod/bossrush/one`): the old Boss Match, now part of Boss Rush.
- **Mod Combos** (`mod/modcombos`): every bonus one mod gives another is declared, and can be switched off there.
- **Trips** (`mod/tools/trips`): one tool that moves the player to a fight and back. Bosses and Combat have grown as shared tools as well.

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
