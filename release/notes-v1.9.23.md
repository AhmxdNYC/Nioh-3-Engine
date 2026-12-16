# Nioh 3 EngineFix v1.9.23 — DLC2 (Shimabara) Patch Support + 4-Core Optimizations

> ## **IMPORTANT — UPDATED FOR THE NIOH 3 DLC2 PATCH (v3.00.01)**
>
> **This release has been updated to support the Nioh 3 DLC2 (Shimabara) patch.**
>
> - **Already have the mod installed?** Run **`Nioh3Updater.exe`** (or update from the in-game **Update** page) to get the DLC2-compatible build.
> - **Fresh install or updater not present?** Download **`Nioh3-1.9.23-full-install.zip`** (or run **`Nioh3-Setup.exe`** / **`Nioh3-Setup-Linux.pyz`**) and install/extract the mod again.

---

## What's New in v1.9.23

### Full Day-1 DLC2 (Shimabara / v3.00.01) Support Across All 4 Mods
- **`Nioh3EngineFix.asi`:** Recognizes DLC2 (`TimeDateStamp 0x6B1FC343`, `SizeOfImage 0x567A000`) as a known build with **432/432** game RVAs, **64/64** patch groups, all 5 structural micro-caves (`P1E7`, `RPA`, `DL`, `ASp4`, `FhLinger`), `ReadFix`, `PoolOpt`, `DXB`, `GpuUploadHeap`, `CBU`/`SRT`, `AutoContinue`, `BootNotice`, `HoldKeyGap`, crash guards (`DevResetGuard`, `PadGuard`, `MotionGuard`, `BannerGuard`, `AiChainGuard`, `AssertGuard`), `HudHide`, `AiTimer120`, and both embedded shaders (`0x29ee0902.file` MPC27 + repacked `0x0104840c.file` GHDM) updated and live-verified.
- **`Nioh3BossRematch.asi`:** All RVAs, call sites, `FormHide`, `FastThrow`, `OrbSkip`, `AttackCancel`, `KeepGear`, `FightNowSpawn`, and `CoverAnchors` updated for DLC2.
  - Added all **Shimabara DLC** bosses & missions (18 new missions, **141** total catalogue rows, new `Shimabara DLC` filter) and all **12 new DLC2 Soul Cores** (126 total).
  - Wired live **DLC2 ownership check** (`System::HasDLC2` bit 9): Shimabara DLC bosses and DLC2-exclusive Soul Cores require owning DLC2 and display `"Buy DLC support Team Ninja!"` when unowned (DLC owners and Picture Scrolls are unaffected).
- **`Nioh3Training.asi`:** All **279/279** RVAs, DLC2 struct shifts, `Load::Character`, `EndMissionConfirmOpen`, `DEATHBLOW` (`KiBreakHp0Stagger`), arena table (**300** rows), BGM table (**27** rows), and DLC2 ownership gating updated and live-verified.
- **`Nioh3CamKiProbe.asi`:** All **22/22** RVAs and **7/7** camera hooks (`CAM ctor`, `VIEW`, `ORBIT`, `BLEND`, `FOV`, `OFFSET`, `LOCK`) updated for DLC2 (`PlayerTab` slot 0 & `MenuManager` offsets).
- **`LooseFileLoader.dll` (v1.3.0) & `Nioh3ModLoader` (v1.0.6):** Audited against DLC2 — both remain 100% compatible as-is with no separate update needed.

### 4-Core CPU & Proton/Wine Optimizations (GH #258)
- **`FewCoresOnly` physical-core detection:** Now counts **physical cores** (`GetLogicalProcessorInformationEx`) instead of logical hardware threads, so 4-core / 8-thread CPUs properly receive the 4-core CPU savers (`AX`, `PD`, `LW = 2`).
- **Auto 4-core defaults (`-1` = auto):** `RD`, `PoolConsolidate`, and `PrioFix` now default to `-1` (automatically ON on `<= 4` physical cores, OFF on larger CPUs), with a one-time migration (`FewCoreOptDefaultV`) for existing configs.
- **4-core `TG_RatioPct` safety clamp:** Clamps `TG_RatioPct` from `125` down to `105` on `<= 4` physical cores to prevent frame-pacing overshoot.
- **Wine / Proton `FLP` fix:** `FileLoadPrio` automatically skips under Wine/Proton (and bails out when `SetThreadPriority` is a no-op), eliminating redundant 1 Hz thread-table walks on Steam Deck / Linux.

### Frame Warp Status Note
- `[Latency] FrameWarp` remains **OFF (`0`) by default**.
- While Frame Warp's `FRAME_GENERATION` / pause-menu guard hooks were hardened for DLC2, toggling **FSR Frame Generation OFF mid-session** while `FrameWarp = 1` can still trigger an FFX teardown abort (`Nioh3.exe+0xBBCA7D` on v2.02) and remains under active investigation — keep Frame Warp OFF if you plan to toggle FSR Frame Generation off mid-session.
