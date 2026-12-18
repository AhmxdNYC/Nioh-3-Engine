## v2.0.11 — Shortcut tabs during Soul Core forms, SkillMod tab, 120 fps group timer

### Fixes
- **Shortcut tabs work during a Soul Core transformation.** While a Soul Core form plays, the mod hides your buttons from the game so you can't trigger anything by accident, and that also blocked switching shortcut tabs (RB + left/right). Now that one combo goes through. Everything else stays blocked as before. To get the old behavior back, set `[Spirit] FormShortcutTabs = 0` in the BossRematch settings.
- **Other mods in the `update`, `scripts` or `plugins` folder get their menu tab.** Mods like SkillMod were running but didn't show up in the mod menu when they were installed in one of those folders. They now get their tab like any other mod.
- **120 fps group timer works on the current Nioh 3.** The GroupTimer120 fix never turned on in game version 3.00.02 (the log said "call write failed"). It now installs on 3.00.02 and on the older 3.00.01.
- Includes everything from v2.0.7–v2.0.10.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**.
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.11-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
