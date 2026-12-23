# arch-3.0: 0 bad links

This branch shows where the mod pack is going, so mods can be matched to it. **It is not a release.** You can match and convert your mod against it now; open a pull request against `arch-3.0`. Every update here is one commit.

**Bad links left: 0.** A bad link is one mod quietly depending on another. The menu and overlay now live in their own module, `mod/tools/menu`, and Engine Fix no longer contains or calls them.

The structure is done. From here on only mods and features change, unless a shared part really needs it.

State of this snapshot: the link check passes (1,100 links). Full test run: 244 passed, 3 failed, 1 skipped. None of the three was a fault in a mod (a missing line in the test list, a test run started without a shell on the path, a missing sign-off); all three pass now. Real game (Steam 3.00.02, one PC), on the version just before the last small fixes: no crash. Not tested: real fights with saving on, frame generation, online play.

New since the last snapshot:

- The link check also runs in every mod's `build.bat`: a mod with an undeclared link does not build.
- Shortcuts and the controller are read by one tool, `mod/tools/input`. Put `[Hotkey]` in your manifest instead of reading keys yourself.
- New mod `mod/heaviermove` (Heavier Movement): jump, fall, animation speed, turn speed, hit stop. A good small example of a mod with its own hooks and tests.
- Attack Names and other parts of the public v2.0.28 now live in this structure.
- Boss Rematch is split: `rematch.cpp` went from 6,440 lines to about 340, the rest is in 16 `rm_*.cpp` files. Picture Scroll fights open the scroll that was picked again.
- The new Mod Forge app (`launcher/forge-app`, `launcher/forge-core`) copies files that several mods of a pack share. Releases still use the old app.

## Safe to match now

- One folder per mod with its own `manifest.ini`, settings file and log. Look at `mod/weather` (small) or `mod/stylemeter`.
- Find game code by byte pattern, never by a fixed address or game version.
- Every mod writes a log with a start line: `mod/shared/start_line.h`. The commit check refuses a mod without one.
- Read and write only your own settings and files. Keep working when any other mod is off or missing.
- Shared things come from the tools in `mod/tools`, named in the manifest with `Uses=`.
- Keep game logic apart from menu and drawing code. A mod adds its own menu page and draws through the shared services; it never needs an edit in Engine Fix.

## Useful

- `CLAUDE.md` for a short tour, `docs/BUILDING.md` to build.
- `py -I tools/arch/arch.py explain "Style Meter"`: what a mod is, needs and gives.
- `py -I tools/arch/arch.py ui`: the map of all mods and links in a window.
