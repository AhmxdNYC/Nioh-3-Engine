# Start here

A mod pack for Nioh 3: many small mods, one loader, one shared menu, and Mod Forge (the desktop app).

## Find things fast

- `py -I tools/arch/arch.py explain "Style Meter"`: a mod's source folder, its manifest, what it needs, what needs it, and what happens when it is off. Works for every mod and tool.
- `py -I tools/arch/arch.py links --mods`: which mods touch each other.
- `py -I tools/arch/arch.py checks`: every automatic check, what it protects and its last result.
- `py -I tools/arch/arch.py ui`: the same as a window. More in `docs/engineer/ARCH-TOOL.md`.
- Every mod is a folder with a `manifest.ini` (name, DLL, settings file, what it uses). `mod/tools` holds the shared tools, `mod/n3engine` is Core, `launcher/shrine` is Mod Forge.
- Tests: `docs/engineer/TESTS.md`. Building: `docs/BUILDING.md`.

## Names

- **Core**: the loader. No features.
- **Menu & Overlay**: the shared in-game menu and drawing.
- **Engine Fix**: performance and game fixes only. It is not the core.
- **Side mods**: everything else.

## Rules the checks enforce

- A mod may use another mod only if its manifest says so (`Uses=`, `Combo=`, `Requires=`), and it must keep working when that mod is missing or off.
- A mod reads and writes only its own settings and files.
- Game code is found by byte pattern, never by a fixed address or game version.
- Shared formats in `mod/shared/abi` are locked (`tools/abi_lock.py`).
- Install the commit check once per clone: `sh tools/hooks/install.sh`. Never skip it.
- `launcher/shrine/out/clash.py` is rewritten by tests: do not commit it.
