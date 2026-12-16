# Nioh 3 EngineFix v1.9.19

Universal GPU optimizations (same picture), a **3-tier Handheld Preset Ladder** tuned at native 1080p with Frame Gen OFF, a fix for Handheld VRS shrine glow and character sharpness, and high-core-count player report telemetry fixes.

## What's New

### Universal GPU Wins (same picture, on by default)
- **Embedded `GHDM` fast Hi-Z shadow depth-reduction shader (`shader_dx12\0x0104840c.file`):** Now bundled directly inside `Nioh3EngineFix.asi` alongside `mpc27` under `[Shaders] FileSwap = 1` (SHA-256 verified against stock v2.02 before swapping, automatic backup to `Nioh3Mod_shader_dx12\original\`, and full revert via `FileSwap = 0` or Restore Vanilla Game). Universal DXIL win across Windows (NVIDIA / AMD / Intel) and SteamOS/Proton (`+2.6%` move on RX 9070 1440p MAX, `+6.4–8.7%` on ROG Ally MAX, `+0.5%` on ROG Ally USER, 100% identical picture).
- **VRAM-scaled `GpuUploadHeap` auto-cap (`[Tuning] GpuUploadHeap_MaxMB = 0`):** Fixes the v1.9.18 bug spotted in 16 GB RTX 5060 Ti reports (`#252`/`#253`/`#254`) where the game's 700 MB upload ring + 322 MB of boot staging hit the hardcoded 1024 MB cap 16 seconds after launch and permanently stopped promoting later level-loaded upload buffers (such as meshlet scene buffers) even with 7 GB of free VRAM. `0` (new default, with one-shot migration from `1024 -> 0`) now auto-sizes by local VRAM budget (`1024 MB` on `<= 10 GB`, `2048 MB` on `12 GB`, up to `4096 MB` [25% of budget] on `>= 16 GB`), while always enforcing the live `< 85%` DXGI VRAM budget guard on every allocation.

### 3-Tier Handheld Preset Ladder & VRS Glow Fix
- **Fixed World Shading (VRS) PSO tracking & sharpness (`VrsWideExclude = 70`):** Fixed a bug in `psoswap.cpp` where Handheld presets did not enable VRS PSO metadata capture, causing shrine glow, lights, and particle effects to degrade. All Handheld presets and wide-VRS switches now use `VrsWideExclude = 70` (glitter guard + sharp characters), restoring full shrine glow (`604 -> 34,318` halo pixels), Kodama, cloak embers, and crisp native HUD.
- **Three Handheld presets in `F10` -> Optimizations -> Preset (`XPRE`)** (verified on ROG Ally at native `1920x1080`, 60 FPS cap, **Frame Gen OFF**, FSR3 ON `REN_RAT 50` vs. stock `43.0` stand / `37.1` walk):
  - **`Handheld Balanced` (`Preset = 7`):** Sharp native render scale (no `XRES`), Optimized levels + half-size SSR + VRS 70 + `SkipRenewFilter` -> **`47.2` stand / `40.8` walk** (`+9.7% / +9.9%`, nearly identical look).
  - **`Handheld Performance` (`Preset = 6`):** Fixed `Preset 6` (`XRES 3` = `0.7x` internal res + VRS 70 + `SkipRenewFilter`) -> **`55.1` stand / `49.9` walk** (`+28.1% / +34.6%`, clean picture with intact glow & 1080p HUD).
  - **`Handheld 60 (max fps)` (`Preset = 8`):** `XRES 4` (`0.6x` internal res) + `RenderDistance 0.70` + VRS 70 + `SkipRenewFilter` -> **`59.6` stand (`1% 49.6`, `0.1% 48.6`) / `54.7` walk** (`+38.7% / +47.4%`, reaches ~60 fps real at native 1080p with Frame Gen OFF, softer distant foliage/rocks).
- **Opt-in `SkipRenewFilter` (`[ExtraPerf] SkipRenewFilter = 0`):** Cleanly skips the full-res combat RenewFilter noise + high-pass post passes (`S+0x1838` / `S+0x1844`, `~0.5 ms` on handhelds, scales with resolution on desktop). Off by default; automatically enabled by Handheld presets 6, 7, and 8.

### Report & Telemetry Fixes
- Raised the per-thread CPU sampler cap in `perfsnap` from `256` to `512` threads so high-core-count CPUs (350–400+ game threads) no longer drop `KIDSTaskScheduler0` and `SynergisticDispatcherTask` from report thread rankings.
- Clarified `"present thread CPU"` in report summaries (was previously labeled `"game thread CPU"` while measuring the presenting thread).
- Deduplicated `[App]ProceduralUpdateSubThread` `HybridPin` boot log lines so `POOLOPT` summary lines stay visible in report key-log tails.
