## v2.0.22 — reports include Boss Rematch and Training again, and name your game build

### Changes
- **Reports include Boss Rematch and Training again.** Since mods moved into their own folders (`Mods\<Name>\`), the Report box and crash reports looked for Boss Rematch and Training settings, logs and file hashes in the wrong folder and showed them as missing. Reports and crash reports now read each mod's files from that mod's own folder.
- **Soul core forms show up in reports.** Each soul core use, the player hide and restore, and the transformations toggle are now part of the report's key lines, so problems such as the character disappearing during a soul core can be traced.
- **Reports name your game build.** The report used to say "known build (v2.02)" on every supported game. It now names the build it detected, for example "game build 3.00.02 (Steam)".

### Fixes
- Includes everything from earlier versions.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**.
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.22-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
