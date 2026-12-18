## v2.0.3 — Update Cleaner Fix (stuck on an old version after updating)

### Fix
- **Updating now removes old mod files from the ASI loader's extra folders.** The ASI loader also loads `.asi` files from `update\`, `scripts\` and `plugins\` inside the game folder, and `update\` takes priority over the game folder. An old `Nioh3EngineFix.asi` / `Nioh3Training.asi` / `Nioh3BossRematch.asi` / `Nioh3CamKiProbe.asi` left in one of those folders kept loading after an update, so the new engine skipped its own modules and the game stayed on the old version (old menu, features showing "pattern not found").
  - `Nioh3-Setup.exe`, `Nioh3Updater.exe`, `Install-Mod.cmd` and Mod Forge's **Update** now back up and remove those old copies, the same way they already did for the game folder itself. Other mods' `.asi` files in those folders are not touched.
- No gameplay or performance changes from 2.0.2.

### Still on an old version?
Close Nioh 3, open your game folder and delete `Nioh3EngineFix.asi`, `Nioh3Training.asi`, `Nioh3BossRematch.asi` and `Nioh3CamKiProbe.asi` from the `update`, `scripts` and `plugins` folders if they are there, then update or run `Nioh3-Setup.exe`.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**.
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.3-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
