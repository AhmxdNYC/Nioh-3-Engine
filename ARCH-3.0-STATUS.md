# arch-3.0: 0 bad links

This branch shows where the mod pack is going, so mods can be matched to it. **It is not a release.** You can match and convert your mod against it now; open a pull request against `arch-3.0`. Every update here is one commit.

**Bad links left: 0.** A bad link is one mod quietly depending on another. The menu and overlay now live in their own module, `mod/tools/menu`, and Engine Fix no longer contains or calls them.

Not in here yet: everything new in the public v2.0.28 (attack names overlay and the other changes). It will be ported into this structure afterwards. Nothing from it is being dropped.

State of this snapshot: everything builds. The link check passes. Full test run: 157 passed, 14 failed, 2 skipped; no fault found in a mod. The failures are tests that still expect the menu inside Engine Fix, and they are being updated. Turning each mod on and off passed. Not tried in the real game yet.

## Safe to match now

- One folder per mod with its own `manifest.ini`, settings file and log. Look at `mod/weather` (small) or `mod/stylemeter`.
- Find game code by byte pattern, never by a fixed address or game version.
- Every mod writes a log with a start line: `mod/shared/start_line.h`. The commit check refuses a mod without one.
- Read and write only your own settings and files. Keep working when any other mod is off or missing.
- Shared things come from the tools in `mod/tools`, named in the manifest with `Uses=`.
- Keep game logic apart from menu and drawing code. A mod adds its own menu page and draws through the shared services; it never needs an edit in Engine Fix.

## Will still change

- `mod/Nioh3EngineFix/src/dllmain.cpp`: it is being split into smaller files (5,069 lines before, 1,021 here).

## Useful

- `CLAUDE.md` for a short tour, `docs/BUILDING.md` to build.
- `py -I tools/arch/arch.py explain "Style Meter"`: what a mod is, needs and gives.
- `py -I tools/arch/arch.py ui`: the map of all mods and links in a window.
