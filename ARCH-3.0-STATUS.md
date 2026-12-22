# arch-3.0: work in progress

This branch shows where the mod pack is going, so mods can be matched to it. **It is not a release and not ready to merge into.** Every update here is one commit.

**Bad links left: 19.** A bad link is one mod quietly depending on another. All 19 go away together when the menu and overlay move out of Engine Fix. The commit that gets there will be titled **"0 BAD LINKS: architecture done"**. Wait for it before merging a mod.

Not in here yet: everything new in the public v2.0.28 (attack names overlay and the other changes). It will be ported into this structure afterwards. Nothing from it is being dropped.

State of this snapshot: Engine Fix builds. The full test run on it is still to come. Not tried in the real game yet.

## Safe to match now

- One folder per mod with its own `manifest.ini`, settings file and log. Look at `mod/weather` (small) or `mod/stylemeter`.
- Find game code by byte pattern, never by a fixed address or game version.
- Read and write only your own settings and files. Keep working when any other mod is off or missing.
- Shared things come from the tools in `mod/tools`, named in the manifest with `Uses=`.
- Keep game logic apart from menu and drawing code.

## Will still change, wait with these

- Menu pages and anything drawn on screen: the menu is about to move into its own module.
- `mod/Nioh3EngineFix/src/dllmain.cpp`: it is being split into smaller files.

## Useful

- `CLAUDE.md` for a short tour, `docs/BUILDING.md` to build.
- `py -I tools/arch/arch.py explain "Style Meter"`: what a mod is, needs and gives.
- `py -I tools/arch/arch.py ui`: the map of all mods and links in a window.
