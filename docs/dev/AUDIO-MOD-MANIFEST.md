# Audio Mod Manifest & Mod Forge Interoperability Guide (for Creators)

Mod Forge natively supports Nioh 3 audio bank mods (`.srsa` / `.srst`) created with **Nioh 2 & 3 Audio Mod Manager** (by Shadow78) or built manually for **LooseFileLoader**.

## How Mod Forge Works With Audio Mods Out of the Box

1. **Shared folder layout (`<Nioh3>/mods/<ModName>/`):**
   - Mod Forge installs dropped `.zip`, `.rar`, `.7z`, `.srsa`, `.srst`, or folder audio mods into `<Nioh3>/mods/<ModName>/` and normalizes bank filenames to lowercase `0x<8hex>.srsa` / `0x<8hex>.srst` — identical to `Nioh3AudioModManager`.
   - Any audio mod installed by `Nioh3AudioModManager` into `<Nioh3>/mods/<ModName>/` automatically appears in Mod Forge too.
2. **Non-destructive On/Off toggling:**
   - **On:** `0x946059b5.srsa` (active for LooseFileLoader)
   - **Off:** `0x946059b5.srsa.shrine-off` (ignored by LooseFileLoader; zero files deleted)
3. **Automatic safety & conflict detection:**
   - Detects bank hash clashes when two enabled audio mods provide the same `0x<8hex>.srsa` / `.srst`.
   - Warns clearly when `plugins\LooseFileLoader.dll` is missing.
   - Recognizes `Nioh3AudioModManager` itself (if dropped as a zip/folder) and guides users to run it outside the game folder rather than dumping Python files into `<Nioh3>`.
   - Protects `package\root.rdb` if a direct `nioh3-rdb-bgm-mod` zip is dropped (so it never silently clobbers Mod Forge's reversible outfit overlay).
   - Updating or uninstalling Mod Forge never deletes community audio mods in `<Nioh3>/mods/`.

## Metadata Formats Supported

Mod Forge reads metadata from **`manifest.ini`** first, and falls back to **`mod.json`**, **`manifest.json`**, or **`nioh3modmanifest.json`** (all existing `Nioh3AudioModManager` zips already work with zero changes).

### Optional `manifest.ini` Template for Audio Mods

Creators (or `Nioh3AudioModManager`'s `creator.py` when exporting a `.zip`) can include a small `manifest.ini` next to the `.srsa` / `.srst` files inside the mod folder:

```ini
; Optional Mod Forge manifest for a Nioh 3 audio bank mod (.srsa / .srst)
; Place next to 0xXXXXXXXX.srsa / 0xXXXXXXXX.srst inside <ModName>/
; LooseFileLoader and Nioh3AudioModManager ignore this file safely.
[Mod]
Name=CombatAudioOverhaul
DisplayName=Combat Audio Overhaul
Version=1.0.0
Author=Shadow78
Description=Replaces weapon hit and parry sounds (banks 0x946059b5.srsa).
Category=Audio
Loader=LooseFileLoader
```

### Supported `[Mod]` Fields

| Field | Required | Notes |
|---|---|---|
| `DisplayName` | Recommended | Clean title shown in Mod Forge (falls back to `Name`, `mod.json` `mod_name`/`name`, or folder name). |
| `Name` | Optional | Short identifier (`A-Z`, `0-9`, `_`). |
| `Version` | Optional | Shown in Mod Forge details (`v1.0.0`). |
| `Author` | Optional | Shown in Mod Forge details (`by Shadow78`). |
| `Description` | Optional | One-line summary shown under the mod card. |
| `Category` | Optional | Recommended: `Audio`. |
| `Loader` | Optional | Informational (`LooseFileLoader`). |

### Notes for `Nioh3AudioModManager` Compatibility

- In `nioh3amm/installer.py`, adding `"manifest.ini"` to `_JUNK_NAMES` (or copying it alongside `mod.json`) ensures `Nioh3AudioModManager` ignores or preserves `manifest.ini` cleanly during validation/install.
- For **BGM swaps without LooseFileLoader**: Mod Forge's outfit system uses Ultimate ASI Loader's virtual file overlay (`Nioh3Engine/Mods/Outfits/overlay/overlay.txt`) so vanilla `package/root.rdb` on disk stays untouched. If a future version of `Nioh3AudioModManager` exports individual loose `.srsa`/`.srst` banks (or Yumia-style `.yumiamod.json` + `.fdata` entries) instead of a full pre-baked `root.rdb`, players can stack BGM swaps and outfits simultaneously with zero clashes.
