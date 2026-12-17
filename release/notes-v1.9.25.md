# Nioh 3 EngineFix v1.9.25 — Introducing Nioh 3 Mod Forge (Windows & Linux / SteamOS)

- Bundled Nioh 3 Mod Forge (Windows + Linux/SteamOS) into Setup, Updater, and standalone downloads
- Auto-fixes Cancel Mod, Nioh3fps, ReShade, OptiScaler, and RenoDX coexistence plus F7/Home keybind clashes
- Adds Windows Start Menu & Linux app search registration plus Steam --launch-game auto-update checks

> **How to get Nioh 3 Mod Forge:**
> - **Fresh install or one-click setup:** Run **`Nioh3-Setup.exe`** (Windows) or **`python3 Nioh3-Setup-Linux.pyz`** (Linux / Steam Deck / ROG Ally). Both install all 4 DLC2-ready Engine Fix mods **and** **Nioh 3 Mod Forge**, and automatically register it in Windows Start Menu / Linux desktop app search.
> - **Already have Engine Fix installed?** Update via **`Nioh3Updater.exe`** or the in-game **Update** page, or grab standalone **`Nioh3ModForge.exe`** (Windows) / **`Nioh3-Mod-Forge-Linux.tar.gz`** (Linux / SteamOS) right from the assets below.

---

## What's New in v1.9.25

### Nioh 3 Mod Forge (`Nioh3ModForge.exe` & `Nioh3-Mod-Forge-Linux.tar.gz`)
- **Zero-renaming mod coexistence (both install orders):**
  - Drop **Cancel Mod**, **Nioh3fps**, or other standalone `dinput8.dll` mods straight into the drop box — Mod Forge automatically converts them to `.asi` (`cancel.asi`, `nioh3fps.asi`) and copies their `.ini` configs without overwriting Ultimate ASI Loader (`dinput8.dll`).
  - **Already had Cancel Mod installed before Engine Fix?** `Nioh3-Setup.exe`, `Nioh3-Setup-Linux.pyz`, and Mod Forge's built-in updater automatically preserve your existing Cancel Mod `dinput8.dll` as `cancel.asi` (keeping `cancel.ini`) before installing Ultimate ASI Loader.
- **Graphics & Overlays category (Mods, Settings & Keybinds):**
  - Drag and drop **ReShade**, **OptiScaler**, and **RenoDX (`*.addon64`)** directly into Mod Forge — they appear as toggleable `OVERLAY` cards under **`Graphics & Overlays`**.
  - Dropping **ReShade** + **OptiScaler** together automatically chains ReShade as `ReShade64.dll` so both load cleanly.
  - **ReShade + Skill Mod + RenoDX DLSS-NR** automatically moves `dxgi.dll` → `d3d12.dll` and sets `[GlobalSets] DontLoadFromDllMain=0` in `dinput8.ini` with a reversible backup (`shrine-coexist-backup/coexist.json`).
- **Unified Settings & Shortcut Conflict Auto-Resolver:**
  - Edit settings across **Engine Fix**, **Camera & Look**, **Boss Rematch**, **Cancel Mod**, **Nioh 3 Skill Mod (`SkillMod.yaml`)**, **ModSuite plugins**, **OptiScaler**, and **ReShade** in one place (with live reload while the game is running and per-setting / per-section reset).
  - Automatically detects hotkey conflicts (such as **`F7`** Boss Rematch ↔ Cancel Mod or **`Home`** OptiScaler ↔ ReShade) and fixes them in 1 click with **Auto-Resolve Conflicts** (plus 1-click **Off** / **Reset** on any binding).
- **Quality of Life & Safety:**
  - **Safe Mod Delete (`✕`)** with confirmation dialog and optional companion `.ini` deletion.
  - **Disable all mods / Launch Vanilla**, **Save Snapshots**, **Health Check**, **Support Bundle** (with scrubbed usernames), **Crash Guard**, and **0% idle CPU**.
  - **Steam Launch Options Auto-Update Wrapper (`--launch-game -- %command%`):** 1-click **Copy Steam Option** in Tools so clicking Play in Steam checks for mod & Mod Forge updates before launching.
- **Linux / Steam Deck / ROG Ally (SteamOS & Bazzite) Out-of-the-Box Support:**
  - Uses native Tk GUI when `python3-tkinter` is installed and automatically falls back to a **zero-dependency built-in Local Web UI** (`shrine_web.py`, Python 3 standard library only) on immutable images like SteamOS and Bazzite where `tkinter` is not pre-installed.

### Engine Fix Core (`Nioh3EngineFix.asi` v1.9.25)
- Includes all 947/947 DLC2 (v3.00.01, Shimabara) verified RVAs, hooks, and performance optimizations from v1.9.24 with version banner bumped cleanly to `1.9.25`.
