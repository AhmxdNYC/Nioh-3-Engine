## v2.0.28 — Settings you change stay changed

### Fixes
- The in-game menu no longer puts old values back over changes made in Mod Forge while the game runs (Engine Fix, Boss Rematch, Training Practice). Only what you changed in game is saved.
- Mod Forge "Reset" puts E1, ESM1 and GPU barrier batching back to their shipped values instead of turning them off.
- Mod Forge shows Training's settings again, re-reads settings when you come back to it, and says truthfully which settings apply live.
- Particle Reducer "off" now really restores particles.
- Controller features = off is respected by Training, Boss Rematch and the meters (it was read from the wrong file).
- With Enemy AI missing, the reset and aggro rows say so instead of reporting success. The summoned-boss HP bar shows without Boss Insert.
- Boss Rematch: one on/off (the Mods page). Its list and Fight-now options apply at once (no restart). Turning its Player page back to defaults no longer switches off the DPS meter. "Needs a newer Training" now says when Training is just off.
- Jumpscare works on its own (built-in boss list, own menu check). The Mods page is its only switch, and turning on the whole "Engine Fix Side Mods" pack never turns it on.
- Mod Forge's report window explains why the report site couldn't be reached and retries once.
- Includes everything from earlier versions.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**.
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.28-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
