## v2.0.17 — Works on every game version, better reports, update loop fixed

### New
- **Mods work on any current game version.** Every mod now finds the game code it needs by pattern, so features that only ran on game 3.00.02 also run on 3.00.01 and other DLC2 versions. If one feature can't find its spot on your version, only that feature turns off, and the log says why. The rest keep working.
- **Better "Report a problem" in Mod Forge.** Reports now send a logs bundle (up to 10 MB) with them, so problems are easier to fix. The window shows what is included before you send. If the upload fails, the report still goes through and the bundle is saved in `Nioh3Reports` next to your settings.
- **"Last launch" line in Mod Forge.** After you start the game from Mod Forge, it shows how many mods loaded and any skipped features or crashes. Click **What loaded** for the details.
- **Linux Mod Forge** gets the same **Report issue** button and last-launch line.
- **Inflate** (opt-in faster loading decompression, `[Patches] Inflate = 1`) now works on game 3.00.01 and 3.00.02. It is still off by default.

### Fixes
- **Update loop fixed.** Updating from inside Mod Forge could fail with "Access is denied" and then get stuck saying "Interrupted update: roll back ... first" every time. The updater now repairs a stuck update on its own. Mod Forge closes during the update, then reopens and shows the result.
- **Mod Forge no longer keeps offering an update you already installed.** It now reads the installed version from the mod files, so you don't need to start the game first.
- Includes everything from earlier versions.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**. If an earlier update got stuck, this one fixes it.
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.17-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
