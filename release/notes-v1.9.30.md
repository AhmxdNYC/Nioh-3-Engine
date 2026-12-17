## Nioh 3 Engine Fix + Nioh 3 Mod Forge `v1.9.30`

### Emergency Boot / Freeze Capture (Mod Forge + Standalone Script)
- **1-click `Freeze Capture (30s)` button in Nioh 3 Mod Forge → Tools:**
  - Launches `Nioh 3` via Steam (or attaches if already running), monitors CPU/RAM, `Nioh3EngineFix.log`, loaded `.asi`/`.dll` mods, and fatal error dialogs for 30 seconds (stopping early on crash/exit), scrubs Windows usernames, saves a local backup in the game folder, and auto-submits the diagnostic report to the issue tracker.
- **Standalone `Nioh3-Emergency-Capture.cmd` script:**
  - Zero-dependency double-click capture script (included as a release asset and in `tools/Nioh3-Emergency-Capture.cmd`) for players experiencing boot freezes or slow loads before Mod Forge is even set up.
- **Mod Forge Update Scanner Fix (`ParseReleasesList`):**
  - Scans all recent releases for the highest semver per channel (`mods` vs `forge`) instead of stopping at the first release, ensuring future standalone `forge-v*` updates are always detected regardless of GitHub API ordering.

### Engine Fix (`Nioh3EngineFix.asi`)
- Carries the verified `v1.9.29` DLC2 build (7 clean PE sections with `.fptable` isolated from `.data`, full VersionInfo, valid `/RELEASE` PE checksum, zero Windows Defender threats).
