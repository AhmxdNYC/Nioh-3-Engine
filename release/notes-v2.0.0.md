## v2.0.0 — Modular Rewrite (Layout 2), 4-Core CPU Hitch Fixes, Full KB/M Mod Menu, Active Hotkeys Tab & Mod Forge v2.0.0

### Highlights
- Modular Rewrite (Layout 2): 21 cleanly separated modules under Performance/ and Mods/ loaded by Nioh3Engine.asi + Common/Core.dll, with automatic settings migration from v1.x installs.
- **4-Core CPU Hitch & Stability Fixes (reports `#268` / `#269` / `#272`):**
  - `PoolConsolidate` stays disabled by default (`0`), eliminating 4-core `TrySync` streaming deadlocks.
  - Lowered background streaming pools (`ResourceLoad`, `RequestLoad`, `MiscAsync`, `TS_MESHLET_REQ`) to `BELOW_NORMAL` priority on `<= 4`-core CPUs so asset streaming stops starving the main game thread (`TrySync` untouched).
  - Kept `Nioh3CamKiProbe` background worker permanently at `BELOW_NORMAL` priority to eliminate periodic CPU spikes on 4-core CPUs.
  - One-time automatic reset (`RedFlagCleanV = 1`) disables legacy high-risk experimental INI toggles (`PoolConsolidate`, `TG`, `LPVR`, `SKYR`, `FOGT`, `CLDR`, `NS`, `PFG`, `FWP`, `[GpuOpt] R2b/R1`, `[Latency] FrameWarp`, `[Latency] MaxFrameLatency >= 2`) once on upgrade so existing configs start clean and stable.
- **Overhauled In-Game Mod Menu (`F10` / `Esc ×3` / `Start ×3`):**
  - **Full Keyboard & Mouse Navigation:** Crisp on-screen mouse cursor, click any tab, sub-tab, toggle, or `< value >` stepper half directly, scroll with mouse wheel, right-click to step left or go back; `W`/`A`/`S`/`D` + Arrows to navigate, `Q`/`E` for Pack tabs, `[`/`]` for Sub-tabs, `Home` for first tab, `Enter` to select, `Esc`/`Backspace` to go back — all cleanly isolated from gameplay while open.
  - **New Active Hotkeys Tab:** Lists every currently enabled hotkey across all active built-in and installed community mods grouped by mod name, with automatic duplicate-key conflict highlighting.
  - **Modpack 2-Level Tab Bar:** `Mods` → `Menu` → `Optimize` → `Report/Notes` → `Hotkeys` → `QoL & Visuals` → `HUD & Meters` → `Combat & Practice` → custom packs & installed mods → `Saves` (at title), with `[LB]`/`[RB]` (`[Q]`/`[E]`) Pack tabs and `[LT]`/`[RT]` (`[`/`]`) Sub-tabs, movable & resizable panel (default 84 columns), and zero reload flash.
- **Nioh 3 Mod Forge v2.0.0 (Bundled for Windows & Linux/SteamOS):**
  - Seamless 1-click Layout-1 → Layout-2 upgrade preserving all user `.ini` settings and archiving legacy root `.asi` files automatically.
  - Native drag-and-drop outfit & skin mod support (Yumia RDB + loose `.g1m`/`.g1t`), automatic DLC2 mod compatibility & duplicate ASI loader checks, unified Settings & Keybinds tabs with conflict auto-resolve, and 1-click Vanilla Mode / Emergency Freeze Capture.

### How to Install / Update
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`** (installs Rewrite v2 + Nioh 3 Mod Forge + Ultimate ASI Loader automatically).
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Existing Mod Forge Users:** Click **Check for Updates** in Nioh 3 Mod Forge — it upgrades seamlessly to Layout 2 and preserves your `.ini` settings.
- **Manual Zip:** Extract **`Nioh3-2.0.0-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
