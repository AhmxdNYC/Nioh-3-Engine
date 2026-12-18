## v1.9.33 — 4-Core Random Freeze Fix (`PoolConsolidate` Disabled by Default) + Mod Forge v1.9.34

### Engine Fix
- **Fixed random freezes on 4-core CPUs (reports `#268` / `#269`):**
  - Disabled `[Patches] PoolConsolidate` by default (`0`) and migrated legacy `-1` (auto) configs to `0`.
  - On 4-core CPUs (`<= 4` physical cores), `PoolConsolidate` merged `TrySync` (stock 1 worker), `RequestLoad` (stock 1 worker), and `MiscAsync` (stock 2 workers) into a shared 3-worker `slot 3` pool (`KIDSTS[s3:TrySync]`), which could lock all 3 workers at 100% CPU and freeze the game during streaming/loading.
  - Existing `Nioh3EngineFix.ini` files with `PoolConsolidate = -1` are automatically migrated to `0` on next launch (`FewCoreOptDefaultV = 2`).
- Includes all previous DLC2 fixes from `v1.9.30`–`v1.9.32` (74× faster DLC2 boot scan, `OBJN` crash guard, `IATS` wrapper cleanup, and 1-click Freeze Capture).

### Nioh 3 Mod Forge (Bundled `v1.9.34`)
- **Native Drag-and-Drop Outfit & Skin Mod Support (Windows + Linux/SteamOS):** Drop any Yumia RDB (`.yumiamod.json` + `.fdata`) or loose-file (`nioh3modmanifest.json` + `.g1m`/`.g1t`) outfit `.zip`, `.rar`, `.7z`, or folder directly into Mod Forge — auto-categorized under **Skins** with On/Off toggles, overlap warnings, Vanilla Mode restoration, and automatic Steam-patch detection. No external `yumia_mod_insert_into_rdb.exe` required.
- **Automatic DLC2 Mod Compatibility & Duplicate ASI Loader Guard:** Flags outdated pre-DLC2 mods (`⚠ OUTDATED FOR DLC2` / `⚠ PRE-DLC2 BUILD`) with 1-click `Disable Outdated`, and detects duplicate Ultimate ASI Loaders with 1-click `Remove Extra Loader`.
