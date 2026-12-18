# Nioh 3 EngineFix v1.9.24 — Full DLC2 (Shimabara) Feature-Sweep Hotfix

> ## **IMPORTANT — UPDATED FOR THE NIOH 3 DLC2 PATCH (v3.00.01)**
>
> **This hotfix completes an exhaustive disassembly & live in-game sweep of every single feature, struct offset, and byte-check across all 4 mods on DLC2 (`v3.00.01`, `TimeDateStamp 0x6B1FC343`).**
>
> - **Already have the mod installed?** Run **`Nioh3Updater.exe`** (or update from the in-game **Update** page) to upgrade cleanly to `v1.9.24`.
> - **Fresh install or updater not present?** Download **`Nioh3-1.9.24-full-install.zip`** (or run **`Nioh3-Setup.exe`** / **`Nioh3-Setup-Linux.pyz`**).

---

## What's Fixed in v1.9.24 (947/947 Live DLC2 RVAs, 0 Warnings Across All 4 Mods)

### Style Meter & Training (`Nioh3Training.asi` — 297/297 RVAs)
- **Style Meter — Yokai Realm Purify (`STYLE PURIFY` / `KIFLAG`):** Fixed DLC2 `je` distance check (`0x24E -> 0x27D`) so Yokai Realm purifies score again on DLC2.
- **Style Meter — Samurai/Ninja Style, I-Frame Dodge / Perfect Evade, Guard & Ninjutsu:** Updated shifted DLC2 offsets for Actor style (`+0xA95C -> +0xA96C`), ActionCtrl i-frame/guard flags (`+0xEA0..EB2 -> +4`), Actor NoHit/NoDamage (`+0xABC0 -> +0xABD0`, `+0xADB1 -> +0xADC1`), Hit/Dmg flags (`+0x14C -> +0x150`, `+0x29E..2AE -> +1`), and Status Ninjutsu gauges (`+0x36AC/B0 -> +0x37EC/F0`, expanded from **3 to 6 slots** for DLC2 — also fixes Practice Infinite Ninjutsu).
- **Training & Practice Tools:** Fixed DLC2 drifts across **BossHUD** root pointer (`+0xA8 -> +0xB0`, 11 sites), **Extra Weapons** (`400B14` prologue), **Practice Freeze / F9 Freeze** (`TimeMgr +0x588 -> +0x590`, `DbgStopCounter +0x59C -> +0x5A4`, `DbgTimeScale +0x624 -> +0x62C`), **Hold Ki Break / Ki Floor** (DLC2 PGO cold-split at `84464E`), **Time of Day / Weather** (`EnvEvent DA7C0`), **NOFIN / KiBreakNoFinisher / BlockDeathBlow** (`329C9F` / `329D1A` / `117A9AC` `rsi -> rdi` stub fix), **Boss AI / Algo / Aggro / BTree / AIDEC**, **PauseMenu**, **CharMgr**, **BossInsert** probes, **KIOBJ**, **IFRAMECT/DM**, and **MissionRequestById** (`0x2239600`).

### Boss Rematch & Soul Core Forms (`Nioh3BossRematch.asi` — 156/156 RVAs, 142/142 Sites)
- **Soul Core Forms:** Fixed `FormHide4` shell alpha (`chr +0x9F0 -> +0xA00`), `FbStyleNow` (`+0xA95C -> +0xA96C`), `OrbSkip` (`o +0x644 -> +0x654`), `FxMute` / `FastSmokeHide` (`EffectCreate` `+0x5C` / `+0x91`), `FormSteerWallRay` (`+0x91C -> +0x92C`, `+0xAB84 -> +0xAB94`), `CoverNativeSmoke`, `ActionCtrl` (`+0xEA0 -> +0xEA4`), `SealDefer`, and re-enabled `FormPreloadCores`, equipped-core tracking, and crouch-cancel count guards on DLC2.
- **Emaki / Replay / Level Sync:** Updated for DLC2's split Emaki table (`G_DATA +0xA88` stride `0x34` -> `G_DATA +0xAD8` stride `0x2C`, fields `-4`), `CharMgr+0x48` enemy table entries (`+0x38`), `MissionQueue` slot (`onlineMode +0x44`, `params +0x4C` 28B), `LvSyncDirty` (`PlayerTab +0x140E -> +0x1435`), and replaced the false-positive `MissionReplayMenu_Decide` match with the real DLC2 replay confirm handler (`0xFF8070`).

### EngineFix (`Nioh3EngineFix.asi` — 472/472 RVAs, 64/64 Patch Groups)
- **Mod Menu & SaveFiles:** Fixed `FreezeGame` counter (`GameMain +0x59C -> +0x5A4`), `InitInputBlockProbe` (`Grva(0x3AA368) + 12` & `mov r8, rcx`), and `SaveFiles` (`kTopMode` RIP mask & soft-reset `+0x279A/9C -> +0x27B2/B4`).
- **Performance, Telemetry & Off-by-Default Tools:** Fixed `AiTimer120` (7 shifted `AI Algo` offsets), `LoadStats` (`kWidgetOff +0x430 -> +0x450`), `PadGuard` (cleanly skips inlined 9th site), `AsyncSlots` (inlined DLC2 `fog` slot 4), `KeepRunningUnfocused` (`vpad.cpp` missing `Grva()` write fix + DLC2 bytes), `FrameOverlap` (missing `Grva()` write fix + 23 missing RVAs), `LoadOnly`, `Tour`, `UiMirror`, `UploadMirror`, `ZInflate`, `FgStamp`, `RenderNodeTimer`, `JT`, `ReplayProf`, and `MemStats`.
- **`Nioh3CamKiProbe.asi` (22/22 RVAs):** Verified 100% clean on DLC2; expanded diagnostic menu scan bound from `0xED` to `0xF4` for DLC2's 160 menus.
- **New Automated Audit Tool (`tools/patch_audit.py`):** Verifies all 1,631 RVA/site/patch entries plus struct-offset anchors and critical byte-checks in one command against any future game patch dump.




---

## NEW: Nioh 3 Mod Forge (Windows & Linux / SteamOS)

**Nioh 3 Mod Forge** is now bundled automatically with **Nioh3-Setup.exe**, **Nioh3-Setup-Linux.pyz**, **Nioh3Updater.exe**, and **Nioh3-1.9.24-full-install.zip**, and is also available as a **standalone download** right here on this release:
- **Windows standalone:** **Nioh3ModForge.exe** (~850 KB, zero dependencies, auto-registers in Windows Start Menu search)
- **Linux / Steam Deck / ROG Ally (SteamOS & Bazzite):** **Nioh3-Mod-Forge-Linux.tar.gz** (native Tk GUI + zero-dependency built-in Local Web UI fallback when python3-tkinter is not installed; auto-registers in desktop app search)

### Highlights
- **Drag-and-drop mod management with automatic coexistence:** Drop .asi mods, plugins/*.dll packs, standalone dinput8.dll mods (**Cancel Mod**, **Nioh3fps**), **Skill Mod**, and graphics overlays (**ReShade**, **OptiScaler**, **RenoDX**). Mod Forge automatically converts standalone dinput8.dll proxy mods into .asi without overwriting Ultimate ASI Loader, chains **ReShade** as ReShade64.dll alongside **OptiScaler**, and auto-fixes **ReShade + Skill Mod + RenoDX** (dxgi.dll → d3d12.dll + DontLoadFromDllMain=0) with reversible backups.
- **Cancel Mod installed before Engine Fix?** Nioh3-Setup.exe / Nioh3-Setup-Linux.pyz now automatically preserves an existing Cancel Mod dinput8.dll as cancel.asi (keeping cancel.ini) before installing Ultimate ASI Loader.
- **All-in-one Settings, Keybinds & Conflict Auto-Resolver:** Edit settings across Engine Fix, Camera & Look, Boss Rematch, Cancel Mod, Skill Mod (SkillMod.yaml), OptiScaler, and ReShade; detect & 1-click auto-resolve shortcut conflicts (such as F7 Boss Rematch ↔ Cancel Mod or Home OptiScaler ↔ ReShade).
- **Safe Mod Delete, Disable All Mods, Save Snapshots, Health Check & Steam Launch Wrapper (--launch-game -- %command%):** Check for mod & Mod Forge updates automatically whenever you click Play in Steam.
