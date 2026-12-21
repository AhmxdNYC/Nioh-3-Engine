## Player-Report Hotfix (`v1.9.28`)

Fixes three pre-existing bugs reported by players (none caused by DLC2):

1. **Fixed Slow-Motion / Low Game Speed After Online Sessions (`Nioh3EngineFix.asi`, GH #311):**
   - `VRROnline = -1` (auto) continues to safely suspend VRR during online/co-op sessions and restore it when back offline.
   - Fixed a bug where opening the mod menu and saving *any* setting while `VRROnline` had temporarily suspended VRR permanently wrote `[Patches] VRR = 0` to `Nioh3EngineFix.ini` — leaving VRR off on all future launches and causing slow motion whenever FPS dipped below 120.
   - Separated the user's saved VRR preference (`g_vrrUserEnable`) from the runtime online suspension switch, plus added a one-time migration (`VrrOnlineSaveFixV = 1`) that restores `VRR = 1` for already-affected INIs (`VRR = 0` with `VRROnline = -1`).
2. **Stopped Active Soul Cores From Being Swapped by Accidental Hotkeys (`Nioh3BossRematch.asi`, GH #309):**
   - Disabled the `F2` / `Shift+F2` / `F3` / `F4` / `F6` soul-core cycling hotkeys by default (`[Spirit] SoulCoreHotkeys = 0`) so pressing `F2` (e.g. for `Nioh3SkillMod` or overlays) never swaps your equipped Yang soul cores or overwrites your save. Set `[Spirit] SoulCoreHotkeys = 1` in `Nioh3BossRematch.ini` if you want to opt in.
3. **Turned Infinite Health OFF by Default (`Nioh3Training.asi`):**
   - Changed `[Summon] PlayerCantDie` default from `1` to `0` so players take normal damage out of the box, with a one-time migration (`PlayerCantDieDefaultV = 1`) that flips the old shipped `1` → `0` on existing INIs. You can still toggle Infinite Health (`1`) or Can't Die (`2`) back on anytime in the Player menu.

### Includes Everything From `v1.9.26`–`v1.9.27`
- Clean 6-section PE layout, complete `VS_VERSION_INFO` metadata, and valid PE checksums to reduce Windows Defender ML false positives.
- **Nioh 3 Mod Forge** (Windows + Linux/SteamOS) bundled in Setup, Updater, and standalone downloads, with default-ON update check on Nioh 3 launch (toggleable in **Mod Forge → Tools**).

### Downloads
- **Windows One-Click Setup (recommended, includes Mod Forge):** `Nioh3-Setup.exe`
- **Linux / SteamOS / ROG Ally Setup (includes Mod Forge):** `Nioh3-Setup-Linux.pyz`
- **Standalone Nioh 3 Mod Forge:** `Nioh3ModForge.exe` (Windows) · `Nioh3-Mod-Forge-Linux.tar.gz` (Linux / SteamOS)
- **Manual / Full Install Archives:** `Nioh3-1.9.28-full-install.zip` · `Nioh3-1.9.28-combined.zip`
- **Updater:** `Nioh3Updater.exe`
