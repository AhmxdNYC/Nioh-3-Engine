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
- **Zero-extra single-mod edit → build → test → smoke-ship**: pack version now lives in `release/VERSION` + runtime `manifest.ini` `Version=` (Engine Fix, Menu, Reports and Mod Forge read it at runtime), patch notes load at runtime from `mod/tools/menu/patchnotes.dat` (no Menu DLL recompile), `tools/gen_ini_defaults.py` uses content-based revisions (no Training/BossRush rebuild unless their defaults change), `tools/fastrel/bump_release.py` bumps metadata with 0 C++ file edits, and `tools/fastrel/release.py` keeps `one_mod` isolation + Mod Combo partner checks active (`--reuse-forge` supported; live scratch proof: `1` rebuilt DLL, `1.29 s` incremental package + audit, `0.92 s` `smoke.py` with `128/128` SHA256 verified and `21/21` player `.ini` preserved).
- **In-game Mod Menu polish**: mouse wheel scrolling works anywhere while open (`PeekMessageA` + DirectInput fallback), `Mods` tab is a straight always-open toggle list with `All mods` sync and clickable pack switches, `Mod Combos` moved to top-level sidebar, `Optimize` renamed to `Engine Fix`, `Overlays` / `Engine Fix` hide cleanly when OFF, and 3rd-party plugins (`*.asi`, `plugins/*.dll`, `.shrine-off`) are dynamically discovered and toggled with Mod Forge `.shrine-off` parity (0/107 hardcoded names).
- **Architecture 3.0 dev docs & graphs**: updated `CLAUDE.md`, `docs/dev/ARCHITECTURE.md`, `docs/BUILDING.md`, `docs/engineer/SETUP.md`, `TESTS.md`, `FEATURES-ENGINEFIX.md`, regenerated `docs/perf-charts/architecture.svg` (`422 -> 13` mod-to-mod links, `0` undeclared, Engine Fix `14.4%`), and added `docs/perf-charts/single-mod-ship.svg` + `docs/dev/diagrams/arch3-single-mod-ship.svg`.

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
