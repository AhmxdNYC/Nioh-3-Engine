## v2.0.9 — Crash fix for mixed installs

### Fixes
- Fixed a crash about 40 seconds after start when Training and the Frame Meter came from different versions (for example after an update that replaced only some mod files). Such a mix now just turns the frame meter off and says so in the log.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**.
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.9-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
- If you crashed with v2.0.8: run **`Nioh3-Setup.exe`** (or `Install-Mod.cmd` from the full-install zip) from v2.0.9 so every mod file is the same version.
