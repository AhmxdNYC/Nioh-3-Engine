## v2.0.25 — FileLinger slot leak fix, game version 3.00.02 in Mod Forge

### Fixes
- Fixed 'Keep data files open' (FileLinger, experimental) leaking file slots over a session, which could make loading screens get slower and eventually hang. Adds a safety valve and open-file counts to logs and reports.
- Mod Forge now recognises game version 3.00.02 and no longer warns 'Unrecognized build' on newer game updates (mods find their game code on any version).
- Reports no longer say 'supported: NO' on game versions the mod runs on; support now comes from whether the game code was actually found.
- Includes everything from earlier versions.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**.
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.25-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
