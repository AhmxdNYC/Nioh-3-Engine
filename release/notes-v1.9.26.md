## Nioh 3 Mod Forge — Auto-Launch With Nioh 3 (Default ON + Toggle)

- **Automatic Update Check on Every Nioh 3 Launch (ON by default):** Starting Nioh 3 from Steam or desktop now automatically triggers **Nioh 3 Mod Forge** in the background via `Nioh3EngineFix.asi` (with Steam environment variables stripped so Steam never gets stuck on "Game already running").
  - **If up to date:** exits silently in the background with zero popup, zero focus steal, and zero RAM/CPU left behind.
  - **If a Mod Suite or Mod Forge update is available:** shows a dark prompt with **Update & Relaunch** (closes Nioh 3 cleanly, installs the update while preserving all `.ini` configs, and relaunches Nioh 3), **Update After Exit**, **Open Mod Forge**, or **Dismiss**.
  - Works both when `Nioh3ModForge.exe` is in the game folder and when run standalone from another folder (automatically linked once Mod Forge connects to your Nioh 3 folder).
- **One-Click On/Off Toggle:** Turn it on or off anytime inside **Nioh 3 Mod Forge → Tools → Launch with Nioh 3 (auto-update mods)** (syncs `[Update] LaunchModForge=1/0` in `Nioh3EngineFix.ini`).
- **Cleaner In-App Mod & Forge Updates:**
  - Prioritizes `*-full-install.zip` for in-app Mod Suite updates while preserving all user `.ini` settings and skipping installer/readme files.
  - Aligns `Nioh3ModForge.exe` app version (`1.9.26`) with the release version to prevent redundant self-update prompts.
  - Uses the most recently updated version marker between `shrine-mod-version.txt` and `Nioh3EngineFix.log`.

### Downloads
- **Windows One-Click Setup (recommended, includes Mod Forge):** `Nioh3-Setup.exe`
- **Linux / SteamOS / ROG Ally Setup (includes Mod Forge):** `Nioh3-Setup-Linux.pyz`
- **Standalone Nioh 3 Mod Forge:** `Nioh3ModForge.exe` (Windows) · `Nioh3-Mod-Forge-Linux.tar.gz` (Linux / SteamOS)
- **Manual / Full Install Archives:** `Nioh3-1.9.26-full-install.zip` · `Nioh3-1.9.26-combined.zip`
- **Updater:** `Nioh3Updater.exe`
