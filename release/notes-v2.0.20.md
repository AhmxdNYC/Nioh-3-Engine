## v2.0.20 — 120 fps enemy approach fix, more report detail

### Changes
- **120 fps: enemies no longer misjudge their approach when your CPU can't hold a steady tick rate.** With the 120 fps cap, each enemy's AI now uses the real time since its own previous AI step instead of an estimate from the current frame. On uneven frame times this stops enemies flipping between closing in and backing off, so you see fewer odd backward dodges and less circling. Steady 60 / 120 fps play is unchanged.
- **Reports include more detail.** Reports now keep room for the 120 fps AI lines, shader cache (PL) skip reasons and devices, and freeze (stall) details, so they don't get cut off by other log lines.

### Fixes
- Includes everything from earlier versions.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**.
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.20-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
