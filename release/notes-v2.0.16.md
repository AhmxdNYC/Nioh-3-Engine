## v2.0.16 — Faster starts, 120 FPS enemy fixes, shortcuts popup

### New
- **Shortcuts popup on first launch.** A small popup asks whether to keep the shortcuts note in the top-right corner: **Keep** or **Hide**. Press **F11**, or hold **View + D-pad Down** on a controller, to show or hide it at any time.
- **Faster game starts.** The saved shader pipeline library (PL) is now on by default. The first start after a graphics driver or game update builds it again, so that one start is not faster.

### Fixes
- **120 FPS enemy fixes now fully install on the current game versions.** The enemy approach-speed fix was being blocked and is now applied.
- **Linux "Launch with":** Steam-style launch lines now work, including `NAME=value` settings and `%command%`. The dinput8 override is added for you automatically.
- **Setup** now opens Mod Forge when it finishes.
- Includes everything from earlier versions.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**.
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.16-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
