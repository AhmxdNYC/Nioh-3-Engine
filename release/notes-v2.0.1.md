## v2.0.1 — Warm Dark Graphite UI Redesign (Mod Forge & In-Game Menu) + DLC2 Weather Fix

### Highlights
- **Warm Dark Graphite UI Overhaul** *(aesthetic direction & palette adapted from `unslop` by `@heydamir`, CC BY 4.0)*:
  - **Nioh 3 Mod Forge (Windows & Linux/SteamOS Web UI):** Rebuilt surfaces and typography around calm dark graphite tones, crisp 1px hairlines, warm ivory text, and restrained antique-gold highlights across Mods, Settings, Keybinds, Tools, Saves, and drop zones.
  - **In-Game Mod Menu (`F10` / `Esc ×3` / `Start ×3`):** Unified Warm Dark Graphite styling across every pack tab, sub-tab, section header, and Report Box — raised active rows with a gold edge accent, bordered sage `[ON]` / muted `[OFF]` / amber `[REPEAT]` pills, and tactile keycap badges in the footer and Active Hotkeys tab.
  - **In-Game Text Overlays:** FPS Counter, Startup Status popup, One-Time Notice, Input History, and Boss/Training side panels refreshed to match the new graphite aesthetic. *(Style Meter, DPS Meter, Frame Meter, and Controller Overlay visuals remain unchanged.)*
- **DLC2 Weather & Time of Day Fixes (`Nioh3Weather` + `Nioh3Training`):**
  - Fixed a DLC2 startup decryption race so `Nioh3Weather` reliably waits for decrypted code bytes before patching weather and time-of-day hooks.
  - Removed the duplicate sky hook copy from `Nioh3Training` so `Nioh3Weather` cleanly owns all weather & time-of-day controls without conflicts.
  - Fixed one-time `[Weather]` settings migration (including cleanup of legacy `[Practice]` weather keys) and Display Reset routing to `Nioh3Weather`.
  - Registered `Nioh3Weather` as a built-in module in Nioh 3 Mod Forge settings and compatibility checks.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0):** Open **Nioh 3 Mod Forge** and click **Update** in the top bar (updates both Mod Forge and the Mod Suite cleanly while preserving all your `.ini` settings).
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`** (installs Rewrite v2.0.1 + Nioh 3 Mod Forge + Ultimate ASI Loader automatically).
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.1-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
