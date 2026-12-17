## Antivirus False-Positive Mitigation + Clean PE Layout (`v1.9.27`)

- **Cleaned up `Nioh3EngineFix.asi` PE structure to reduce Windows Defender ML (`Bearfoos.A!ml`) false positives:**
  - Merged 23 tiny custom ASM data sections (`drgdata`, `dpdata`, `jtdata`, `pmdata`, etc.) into standard `.data`, bringing `Nioh3EngineFix.asi` down from **29 sections to the 6 standard Windows DLL sections** (`.text`, `.rdata`, `.data`, `.pdata`, `.rsrc`, `.reloc`).
  - Fixed PE `VS_VERSION_INFO` string-table casing (`040904B0`) and populated complete Windows metadata (`CompanyName`, `ProductName`, `FileDescription`, `FileVersion`, `ProductVersion`, `InternalName`, `OriginalFilename`, `LegalCopyright`) on both **`Nioh3EngineFix.asi`** and **`Nioh3ModForge.exe`**.
  - Enabled `/RELEASE` and recomputed the Windows PE header checksum after PDB path scrubbing so the shipped `.asi` carries a valid PE checksum.
- **Documentation:** Added an **Antivirus / Windows Defender False Positives & SHA-256 Verification** note to `README.md`.
- Includes everything from `v1.9.26` (default-ON Mod Forge update check on every Nioh 3 launch with On/Off toggle in **Mod Forge → Tools**, plus bundled Mod Forge in Setup, Updater, and standalone Windows/Linux downloads).

### Verify Download Integrity
Every binary hash is listed in **`SHA256SUMS.txt`** on this release (`Nioh3EngineFix.asi` SHA-256 prefix: `f6a25f9ac562`). If Windows Defender still flags a fresh unsigned download before cloud reputation builds, open **Windows Security → Protection history → Allow on device** (or exclude the `Nioh3` folder).

### Downloads
- **Windows One-Click Setup (recommended, includes Mod Forge):** `Nioh3-Setup.exe`
- **Linux / SteamOS / ROG Ally Setup (includes Mod Forge):** `Nioh3-Setup-Linux.pyz`
- **Standalone Nioh 3 Mod Forge:** `Nioh3ModForge.exe` (Windows) · `Nioh3-Mod-Forge-Linux.tar.gz` (Linux / SteamOS)
- **Manual / Full Install Archives:** `Nioh3-1.9.27-full-install.zip` · `Nioh3-1.9.27-combined.zip`
- **Updater:** `Nioh3Updater.exe`
