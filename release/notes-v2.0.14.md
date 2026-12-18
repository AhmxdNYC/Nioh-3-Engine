## v2.0.14 — Updater SSL fix, native Linux Mod Forge, Folders & files

### Fixes
- **The updater no longer fails with SSL errors** (such as "invalid session id") when antivirus or security software scans HTTPS traffic. It now retries on its own with safer connection settings.
  - **If your updater is stuck on that error,** download **`Nioh3-2.0.14-full-install.zip`** once and extract it into your Nioh 3 game folder. Updates work normally after that.
- **Linux Mod Forge opens in its own window, with nothing to install.** It no longer needs python3-tk or a browser.

### New
- **Mod Forge > Tools > "Folders & files".** One button for every mod folder, .ini, log, crash report and save folder, plus Copy path.
- **"Asset loading log (for slow-load reports)" in the mod menu's Report tab.** If loading screens are slow for you: turn it on, play until a slow load happens, then send a **Report** from the mod menu. It applies right away, with no restart.
- **"Enemy behaviour timing fix (120 cap)" is now on Optimize > Game** in the mod menu, so it's easy to find. Still off by default.
- Includes everything from v2.0.7–v2.0.13.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**.
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.14-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
