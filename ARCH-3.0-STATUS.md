# arch-3.0: the current state of our work

This branch shows where the mod pack is going, so mods can be matched to it. **It is not a release.** Match and convert your mod against it, and open pull requests against `arch-3.0`. Every update here is one commit.

State of this snapshot: all mods load in the real game (Steam 3.00.02, one PC) in the build of today, and the offline tests pass, also the one that switches every mod on and off. What is new below has **not been played yet**, and the last few source changes (Engine Fix's start, the tools) are newer than the build that was started. Not tested: online play, game version 3.01.01, and what a player without the DLCs sees.

New since the last snapshot:

- **Combat Flow** (`mod/combatflow`): one mod in place of Cancel and Extra Weapons. Breaking off attacks, a third weapon for each style, and the speed of Guardian Spirit attacks. It takes over the settings of the two old mods.
- **Replacing a mod**: one line in the manifest, `Replaces=`. Mod Forge, the installer, the updater and the loader follow it.
- **Mod Forge, installer and updater keep no copy of what a mod says about itself.** Names, texts, rows and colours come from the mod's own manifest, so a change in a mod needs no edit there.
- **A change inside one mod builds and tests that mod**, the cases it is part of and the link checks (`tools/fastrel`, `--base <last green commit>`). Shared code and releases still run everything.
- **Architecture app** (`tools/arch`): a Live page that shows who edits, builds and tests what, a calmer look, closed groups with search.
- **Roguelike**: more and different enemies in bigger groups, more Ki, starting powers, no loot on the ground, every Martial Art and ninjutsu with its levels, plain class names, cards with their real name and what they do.
- **Leaving a run** after a used soul core no longer ends on the title screen, and no soul core starts by itself after loading (both tested outside the game only).
- **Combat Colors**: a colour for talismans, on the weapon and for what is thrown or shot.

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
