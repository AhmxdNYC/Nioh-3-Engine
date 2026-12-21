## v2.0.6 — Automatic cleanup of old mod files (no player action needed)

### Fix
- **The mod now cleans up old copies of itself automatically.** If an old `Nioh3EngineFix.asi`, `Nioh3Training.asi`, `Nioh3BossRematch.asi` or `Nioh3CamKiProbe.asi` is sitting in the game's `update\`, `scripts\` or `plugins\` folder (left over from an older version), the game kept running that old version after updating: old menu, features showing "pattern not found".
  - `Nioh3Engine.asi` now moves those old copies into `Nioh3-old-asi-backup\` by itself when the game starts. The launch after that runs the new version. Nothing to delete by hand.
  - **New in 2.0.5:** also handles an old copy left in the game folder itself after updating with an older Mod Forge (it is moved only when the new module next to it is newer).
  - **New in 2.0.6:** Nioh 3 Mod Forge also does this cleanup every time it opens (including the automatic launch at game start), and the update site now serves the new updater's file list, so every update route works: Mod Forge (old or new), `Nioh3Updater.exe` (old or new) and `Nioh3-Setup.exe`.
  - Other mods' files in those folders are never touched.
- Includes v2.0.4's automatic cleanup and v2.0.3's installer/updater cleanup. No gameplay or performance changes from 2.0.2.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**, then start the game twice (the first start cleans up, the second runs the new version).
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.6-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
