# Nioh 3 EngineFix v1.9.18

A major CPU and GPU performance and frame-pacing release with **identical visuals** (every default-on change produces the exact same picture), plus a live game-data Hell Rising DLC ownership gate. Built on top of public v1.9.17 (preserving the Beyond Infinity timing trainer and Player Training Tools section).

## What's New

### CPU Optimizations (same picture, on by default)
- **Fixes four background loading and tile-cache spin-locks (`MLM`, `TSQ`, `TSM`, `UTM`):** Background streaming threads (`MuscleLoadManager`, `TrySyncManager`, `TrySync`/`RequestLoad` jobs, and `KTGLGraph.Cache.UpdateTileMapping`) no longer spin at 100% CPU when waiting on async I/O or a full tile-mapping fence ring. Cuts wasted core burn on 4-core/6-core CPUs, handhelds, and high-core-count desktops alike.
- **Job scheduler improvements (`WF`, `J2`):** Wakes worker threads in forward order (`0 .. N-1`) so the push-target worker wakes first instead of last, and eliminates redundant locked priority swaps (`xchg`) and 10 missed read-only `lock cmpxchg` instructions after every job.
- **Faster object and bone updates (`SFA`, `SFB`, `LRL`, `OPF`):** Eliminates a hot store-forwarding stall in slot counting, vectorizes the bone matrix update loop with Full-SSE (0-ULP exact), replaces two hot read-only atomic loads with plain loads, and adds software prefetching across six cold object loops.
- **Thread-pool sizing and hybrid CPU pinning (`MeshletCap = 4`, `HybridPin = 1`):** Caps the excess `TS_MESHLET_REQ` worker pool at 4 threads (instead of `LogicalCores - 2`) and enables the engine's built-in P-core / E-core CpuSet pinning + QoS hints on hybrid Intel/AMD CPUs (automatic no-op on uniform CPUs).
- **Opt-in advanced switches (off by default in `Nioh3EngineFix.ini`):** `NS = 0` (`NS_Pauses = 8`, `NS_YieldEvery = 32`), `PFG = 0`, `PrioFix = 0`, `PoolConsolidate = 0` (kept disabled), and `[Tuning] HybridPin_SingleCCD = 0` for dual-CCD CPUs.

### GPU Optimizations (same picture, on by default)
- **Engine-native DX12 Barrier & Cleanup Pack (`DXB = 1`):** Hooks directly inside KTGL's render-command submission path (zero D3D12 vtable overhead) to skip redundant `ClearState(NULL)` calls before `Close()` and batch consecutive clear, copy, render-target, and UAV resource barriers into single `ResourceBarrier(N)` calls.
- **Local VRAM Upload Heap Promotion (`GpuUploadHeap = 1`, `[Tuning] GpuUploadHeap_MaxMB = 1024`):** On discrete desktop GPUs with Resizable BAR / SAM support and sufficient VRAM budget, promotes `D3D12_HEAP_TYPE_UPLOAD` buffers (including the game's 700 MB upload ring) into CPU-visible local VRAM (`D3D12_HEAP_TYPE_GPU_UPLOAD` or `CUSTOM WRITE_COMBINE + L1`), eliminating PCIe upload spill stalls. Automatically skips UMA/handheld GPUs, Wine/Proton, and low-VRAM cards, and fixes the `D3D12_OPTIONS16` feature query index (`43 -> 45`) in ReBAR/memory telemetry.
- **Expanded Selective World Shading (VRS mode 3):** Expands the selective world vertex-shader allowlist from 3 to 571 verified world, terrain, and foliage shaders while keeping characters and HUD at crisp `1x1` shading. Also ensures compute-only shader swaps no longer invalidate graphics PSO VRS tagging. Desktop `[Perf] VrsCeiling` stays `0` (off) by default; players who enable Selective VRS automatically get the expanded coverage.

### Boss Match, Training & Soul Cores
- **Hell Rising (Keian) DLC ownership gate:** When Hell Rising (`HasDLC1`, Steam app 4003950) is not owned, Hell Rising bosses and DLC-exclusive soul cores stay visible in Boss Match, Training (`Train here`, `Choose an arena`, `Summon a boss`), Equip Soul Cores, and F2 core cycling marked `X BUY DLC SUPPORT TEAM NINJA` with footer `"Buy DLC support Team Ninja!"`, and cannot be started, summoned, or equipped. Determined directly from the game's own mission table era tag (`era == 8`), `ItemMaster` `+0x186` DLC1 flag, and ownership bitset (zero hardcoded IDs); DLC owners and Picture Scrolls remain completely unchanged.

### Reporting & Telemetry
- **Expanded player report diagnostics:** Uploaded player reports now preserve key CPU/GPU optimization summary lines (`POOLOPT`, `DXB`, `GPUUP`, `RB`, `WF`..`OPF`, `MLM`..`UTM`) alongside existing crash/frame-time logs.

## Updating & Reverting
- Existing `Nioh3EngineFix.ini` files automatically pick up all new default-on `[Patches]` optimizations when those keys are not yet present in your INI.
- Every new CPU and GPU optimization can be toggled individually **in the in-game mod menu (`F10` -> Optimizations -> CPU / GPU)** or under `[Patches]` in `Nioh3EngineFix.ini` (save and restart the game to apply).
