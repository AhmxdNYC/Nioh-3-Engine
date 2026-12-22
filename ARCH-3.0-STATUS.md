# arch-3.0: 0 bad links

This branch shows where the mod pack is going, so mods can be matched to it. **It is not a release.** You can match and convert your mod against it now; open a pull request against `arch-3.0`. Every update here is one commit.

**Bad links left: 0.** A bad link is one mod quietly depending on another. The menu and overlay now live in their own module, `mod/tools/menu`, and Engine Fix no longer contains or calls them.

Not in here yet: everything new in the public v2.0.28 (attack names overlay and the other changes). It will be ported into this structure afterwards. Nothing from it is being dropped.

State of this snapshot: everything builds and the link check passes (1,030 links). Full test run: 185 passed, 2 failed, 1 skipped. Both failures were faults in the tests; they are fixed here and pass. Real game (Steam 3.00.02, one PC): starts and closes normally, 120 fps in the field over 2 minutes, no crash. Not tested: real fights with saving on, frame generation, online play.

New since the last snapshot:

- The link check is strict. Every undeclared link is refused, old or new, also at commit time.
- The game waits at start for the mods that must be there first. If your mod changes something before the game's own start, put `BeforeGame=1` in its manifest and set its ready key; see `mod/n3engine/src/startgate.h`. Most mods don't need this.
- The new Mod Forge app (one program for Windows and Linux) is in `launcher/forge-app` and `launcher/forge-core`. Releases still use the old one.

## Safe to match now

- One folder per mod with its own `manifest.ini`, settings file and log. Look at `mod/weather` (small) or `mod/stylemeter`.
- Find game code by byte pattern, never by a fixed address or game version.
- Every mod writes a log with a start line: `mod/shared/start_line.h`. The commit check refuses a mod without one.
- Read and write only your own settings and files. Keep working when any other mod is off or missing.
- Shared things come from the tools in `mod/tools`, named in the manifest with `Uses=`.
- Keep game logic apart from menu and drawing code. A mod adds its own menu page and draws through the shared services; it never needs an edit in Engine Fix.

## Will still change

- `mod/Nioh3EngineFix/src/dllmain.cpp`: it is being split into smaller files (5,069 lines before, 312 here).

## Useful

- `CLAUDE.md` for a short tour, `docs/BUILDING.md` to build.
- `py -I tools/arch/arch.py explain "Style Meter"`: what a mod is, needs and gives.
- `py -I tools/arch/arch.py ui`: the map of all mods and links in a window.
