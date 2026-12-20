## v2.0.27 — Standalone meters + mod dependencies

### New
- Style, DPS and Frame Meter work without Nioh3Training or Boss Match.
- The Mods page (and Mod Forge, same switch) is the only on/off for the meters, and it's live: no restart.
- Each meter has its own tab under HUD & Meters.
- A missing or disabled meter shows as "not loaded" instead of breaking anything.
- Mods can declare Requires= and it's enforced everywhere.

### Fixes
- Boss Match: "Reset page defaults" no longer turns the DPS meter off.

### Notes
- Update the whole mod (Mod Forge **Update**, Setup, or the full-install zip): the new mod manifests, the loader and EngineFix belong together in this version.
- Includes everything from earlier versions.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**.
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.27-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
