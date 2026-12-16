# Nioh 3 EngineFix v1.9.20

Introduces **Native DX12 Frame Warp** (vendor-agnostic late camera reprojection that cuts camera input latency with **automatic FSR Frame Generation support**, off by default and toggleable live in `Settings > Game`) plus **Special Effects / VFX Performance Telemetry** in logs and reports.

## What's New

### Native DX12 Frame Warp (OFF by default — `Settings > Game > Frame warp`)
- **Live toggle in the in-game Mod Menu (`F10` / `Start x3` -> Settings -> Game -> `Frame warp`):** Starts **OFF** (`[Latency] FrameWarp = 0`) with zero hooks, zero GPU allocations, and 100% stock behavior until you turn it on. Applies live without restarting the game.
- **Auto-supports Frame Generation (AMD, NVIDIA, Intel, Handhelds):**
  - **Frame Gen OFF (Mode A):** Re-aims the finished back buffer to the latest camera pose right before display using a player-pivot homography (keeping your character stable during camera pans).
  - **FSR Frame Gen ON (Mode B, automatic):** Automatically detects AMD FSR Frame Generation and installs a native DX12 `presentCallback` on the FSR PresentQueue (`ON (FSR Frame Gen)` shown in the menu), late-warping both generated frames (spherical orbit midpoint pose) and held real frames to cut FSR Frame Gen's ~0.5-frame hold latency (~60 us avg CPU overhead; verified live on RX 6650 XT with 0 faults).
- **100% Unwarped HUD & Mod OSD:** Snapshots the game's HUD-less color buffer and R8 UI mask on the game queue before interpolation so the game HUD, minimap, weapon icons, and mod overlays stay razor-sharp during fast camera turns.
- **Smart Safety Gating & Clean Live Toggle OFF:** Automatically bypasses menus, pause screens, cutscenes, lock-on, sub-`0.05°` idle jitter, and camera cuts (`FrameWarpMaxDeg = 12.0`), with a gated online right-stick turn predictor. Turning `Frame warp` OFF live cleanly uninstalls the callback while leaving FSR Frame Gen running uninterrupted.

### Special Effects / VFX Performance Telemetry (`vfxstats`)
- **Zero-hook CPU & GPU VFX Measurement:** Tracks live `EffectManager` emitters, `EffectThreadManager` `Disp` and `NoDisp` worker queues, all 9 `[App]EffectUpdate*` worker threads, `PAM1` particle emission rate (even at stock `ParticleAmount = 100%`), and per-view GPU particle groups/counts.
- **Better Reports & Hitch Diagnosis:** Logs a 30-second `VFX:` summary line, includes a `vfx` telemetry block with slow-vs-normal frame correlation (`> 1.25x` avg frame time) in `perfsnap` reports, and appends live VFX counts to every `HITCH` line.
