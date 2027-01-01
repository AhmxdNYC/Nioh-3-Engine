# Every performance change

This page lists every change we have made to make Nioh 3 faster, also the ones that are off, gone or never worked. For settings and what limits the frame rate read the [Nioh 3 performance guide](NIOH_3_PERFORMANCE.md).

- There are **216 entries**: 84 on (9 of them only for some PCs), 75 off, 9 removed and 48 rejected. An entry can cover a few switches that belong together.
- **122 were measured in the game** in some way. 40 have only a figure from outside the game, from a group of changes, or an estimate. 54 have no measurement.
- Most fixes save processor work. They give more frames only when the processor is the limit. On a handheld the graphics chip is, and the gain is mostly heat and power.
- The big ones: sleeping waits on 4 cores, constants on a PC with a slow link to the card, loading under Proton, frame generation on the Ally, and World shading.
- Many small ones are on because they give the same result with less work, not because a gain was seen. The list says so.

## How to read it

| Word | Meaning |
|---|---|
| On | The mod starts with it, for everybody. |
| On for some PCs | The mod decides: only with few processors, or only under Proton. |
| Off | It is in the mod and you can turn it on. |
| Removed | It was in a version or a full test build of the mod and is gone. |
| Rejected | It was tried and never became part of the mod. "Unfinished" means that nobody measured it to the end. |

State: version of 25 December 2026 (commit 407c95618). The public version 2.0.29 differs in a few places, see [the end of the page](#public-2029).

| Name | Machine | Limit |
|---|---|---|
| PC | Ryzen 5 7600X, RX 9070, Windows 11, 1440p | card at high settings, processor at lower ones |
| PC 2 | Ryzen 5 5600X, RX 6650 XT, Windows, 1080p, card behind a slow link of about 0.8 GB/s | processor, often |
| Ally | ROG Ally X, Linux with Proton, 25 W for processor and graphics together | graphics and power |

Our own benchmarks ran on AMD only. Intel processors and NVIDIA cards appear only in [player reports](NIOH_3_PERFORMANCE.md#hardware-from-player-reports).

- "4/4" is 4 cores and 4 threads. The PC was held to that number for the test.
- "±" is the standard error. "Noise" means that equal runs differ as much.
- A comparison inside one start of the game counts most. Separate starts differ by about 5 % on the PC and by 5 to 15 % on PC 2.
- "Private note" is a working note that is not published. "GH" and "#" numbers are our own references. Settings files are named without their folder; they are in [`mod/`](../mod).
- Figures that were withdrawn later are named as such, and the later figure counts.
- The charts come from [`docs/perf-data`](perf-data) and are drawn by [`tools/perf-charts/draw.py`](../tools/perf-charts/draw.py).

## All fixes together

![Final benchmark, average fps](perf-charts/final-bench-average.svg)

![Final benchmark, 1 percent low](perf-charts/final-bench-low.svg)

Two fight chunks per bar are few. The PC's jump with frame generation off did not come back: switched live in one start, the same-picture fixes gave 0 to +2.5 % there. PC 2 with frame generation on and the Ally with the fixes alone got slower in this test. The current version has not been compared with the bare game in this way.
Sources: [final-bench/report.md](final-bench/report.md), [BENCHMARKS.md](BENCHMARKS.md).

## Overview

**Waiting without spinning**

| Change | Key | State | Measured | Result |
|---|---|---|---|---|
| [Meshlet wait sleeps](#mw) | `MW` | On | yes | PC held to 4 cores / 4 threads: +82 % fps. Flat on 4/8 and 6/12 |
| [Worker task wait sleeps](#aw) | `AW` | On | yes | PC held to 4/4: +69 % fps. 6/12: first +11 %, later +2.5 % |
| [Two more waits, only on few cores](#ax) | `AX`, `PD` | On for some PCs | yes | 4/4: +13 % fps. 6 and more cores: about -3 % |
| [Renderer drain wait sleeps](#rd) | `RD` | On for some PCs | partly | Under 2 % processor time on 4 cores, fps unchanged |
| [Look briefly before sleeping](#waitspinus) | `WaitSpinUs` | Off | no | Not measured |
| [PlayStation pad vibration loop sleeps](#hv) | `HV` | On | partly | Frees most of a core while an effect plays |
| [Window message loop sleeps](#w3) | `W3` | On | partly | 0.25 to 0.6 of a core |
| [The same loop under Proton](#w3winesleep) | `W3WineSleep` | On | partly | About 24,000 wake-ups per second removed |
| [Frame wait with a 2 ms timeout ([Patches] R1)](#r1_timeoutms) | `R1_TimeoutMs` | On for some PCs | yes | Ally: +0.26 % fps, noise |
| [Frame limiter sleeps](#l1) | `L1`, `L1OnWine` | On | partly | Ally with DS: 4.12 to 3.37 cores at a 30 fps cap |
| [Main loop retry sleeps](#ds) | `DS` | On | yes | PC at a 60 fps cap: 5.27 to 4.98 cores. PC 2: no change |
| [Main loop asks five times as often](#dq) | `DQ` | On | partly | No clear result |
| [DS learns how late its timer is](#ds_adaptivewake) | `DS_AdaptiveWake` | Off | yes | No fps, more processor use |
| [Graphics fence wait sleeps](#gf) | `GF` | On for some PCs | yes | Ally: main thread 85 % to 32 % busy, fps unchanged |
| [Present wait sleeps](#w6) | `W6` | On | yes | Processor time, not frames. Old "+7 to +12 % fps" withdrawn |
| [Fewer wake-ups while a resource changes state](#rwb) | `RWb` | On | no | Not measured alone |
| [Pause in the end-of-frame spin](#s1) | `S1` | On | no | Not measured |
| [Idle workers look without locking](#j1) | `J1` | On | yes | 4 cores at a 60 fps cap: 3.3 to 4.0 % less processor time |
| [Pause in the empty job search](#ns) | `NS` | Off | no | Not measured |
| [Stage worker sleeps while it waits](#sjw) | `SJW` | Off | no | Not measured |
| [GF, W6 and RWb only during loads](#loadonlycpufixes) | `LoadOnlyCpuFixes` | Off | no | Not measured |
| [Park the wait for a frame](#fwp) | `FWP` | Removed | no | Not measured |
| [One switch for all sleeps](#coolcpu) | `CoolCpu`, `CpuWaitPreset` | Rejected | no | Not measured |
| [Real sleep in the end-of-frame drain](#sn) | `SN`, `DN` | Rejected | partly | At most +0.7 to 1 % |
| [Sleep at the frame cap](#capsleep) | `CapSleep` | Rejected | no | The same as L1 |
| [Exact timer for MW and AW](#precisewait) | `PreciseWait` | Rejected | partly | At most 0.03 ms per frame to win |
| [Sleep on a full command ring, pause between retries](#ringfullwait) | `RingFullWait`, `CasPause` | Rejected | no | Only started in a bundle |
| [Skip a cache wait](#cachewaitskip) | `CacheWaitSkip` | Rejected | yes | The code never runs in play |

**Job system, thread pools and priorities**

| Change | Key | State | Measured | Result |
|---|---|---|---|---|
| [Pools sized for the cores the game may use](#kidstscap) | `KidstsCap` | On | yes | Helps on 4 cores only together with FileLoadPrio |
| [No wake-up without work](#wk) | `WK` | On | partly | Skips 0.3 % of wake-ups on the Ally |
| [One wake-up at a time](#wg) | `WG` | On | yes | PC: -4.9 % standing, -5.5 % moving, in separate launches |
| [Gate only when all cores are busy](#wg_auto) | `WG_Auto` | Off | no | Not measured |
| [Empty effect workers stay asleep](#ed) | `ED` | On | no | Not measured |
| [Wake the worker that got the job](#wf) | `WF` | On | no | Not measured |
| [More plain reads instead of locked ones](#j2) | `J2`, `LRL` | On | partly | LRL: about 0.0002 of a core |
| [18 plain reads in worker code](#lk) | `LK` | On | partly | Only in bundles: noise |
| [25 plain reads on the main thread](#ma) | `MA` | On | yes | +1.43 % and -2.48 %: noise |
| [Meshlet page maps read without locks](#m2) | `M2` | On | yes | PC 2: +1.3 % fps inside a 30 % spread |
| [Smaller version of M2](#m2s) | `M2S` | Off | partly | Mixed: +5.1 % and -3.6 % processor time without it |
| [Fast and slow Intel cores](#hybridpin) | `HybridPin` | On | no | Never measured: we have no such processor |
| [Spinning pools at normal priority](#priofix) | `PrioFix` | On for some PCs | no | Not measured alone |
| [Fewer workers on handhelds](#workercap) | `WorkerCap` | Off | no | Not measured |
| [Three more workers on small processors](#p12) | `P12` | Off | yes | No gain on the PC, +0.2 % on PC 2 |
| [Fewer meshlet threads](#meshletcap) | `MeshletCap` | Off | yes | Four threads were not better in anything |
| [Eleven pools become two](#poolconsolidate) | `PoolConsolidate` | Off | no | Froze the game for players |
| [Bigger job portions](#pfg) | `PFG` | Off | partly | At most 0.008 of a core to win |
| [Render threads first](#rtp) | `RTP` | Off | yes | PC 2: +0.1 % |
| [Meshlet workers at the highest priority](#mrp) | `MRP` | Rejected | yes | PC: -2.5 % fps |
| [Release the frame step early](#framestepearly) | `FrameStepEarly` | Rejected | no | Never started |
| [Hidden effects on their own pool](#e2) | `E2` | Rejected | no | Not measured |
| [No throw-away threads per area](#skipinlinepool) | `SkipInlinePool` | Rejected | no | Not measured |
| [Old launch scripts](#cpu_spec_class) | `CPU_SPEC_CLASS`, `PhysicsThreads` | Rejected | yes | 115.9 to 111.9 and 112.8 fps; physics threads 112.6 against 113.3 |

**The same result with less processor work**

| Change | Key | State | Measured | Result |
|---|---|---|---|---|
| [No reading back from upload memory](#w1) | `W1`, `W2` | On | partly | 11 to 22 % of the main thread before the fix |
| [The same for letters](#w1b) | `W1B` | On | yes | PC 2: +0.1 % fps |
| [Interface built in normal memory](#uq) | `UQ`, `UiQuadMirror` ... | On | partly | 95 to 6 microseconds per 200 elements, outside the game |
| [Faster search for the boss Ki bar](#kibarfastwalk) | `KiBarFastWalk` | Removed | partly | Reading the slow buffer cost more than it saved |
| [Render settings copied in bigger pieces](#rpa) | `RPA` | On | partly | Estimated 0.07 to 0.1 ms per frame on the Ally |
| [Faster search in the draw list](#b) | `B` | On | yes | PC: -0.11 %, nothing. Old "+5 %" is wrong |
| [Page count every fourth frame](#pp) | `PP` | On | yes | PC: +0.13 and +0.92 %, noise. Old "+2.9 %" withdrawn |
| [Material lookups kept for a frame](#fpc) | `FPC` | On | no | Not measured |
| [Body boxes four numbers at a time](#aabb) | `AABB` | On | yes | PC 2: 47.84 to 47.37 fps, noise; about half a core less |
| [Body part rotations remembered](#bpo) | `BPO` | On | partly | Estimated 0.12 to 0.25 ms per logic step |
| [Bone matrices four numbers at a time](#mq) | `MQ` | On for some PCs | yes | PC: +0.3 to +0.7 %, both runs invalid. On under Proton only |
| [One locked write instead of four](#c419) | `C419` | On | yes | PC 2: +0.5 % |
| [Fetch the next object early](#cp) | `CP`, `SPF` | On | partly | Ally with DL: 29.43 to 29.78 fps, noise |
| [No search whose answer is thrown away](#dl) | `DL` | On | partly | Estimated 0.01 of a core |
| [One lock per texture instead of one per tile](#pt1) | `PT1` | On | yes | PC: +0.3 %, noise |
| [Next texture fetched early](#p1e7) | `P1E7` | On | partly | No clear signal |
| [Three small cuts in the object update](#sfa) | `SFA`, `SFB` ... | On | no | Not measured in the game |
| [Shadow tiles and page countdowns](#vst) | `VST`, `MPT` | On | no | Not measured in the game |
| [Closed menus do not ask for a pause](#pgr) | `PGR` | On | partly | The question costs 0.5 to 0.8 % of the logic thread on the PCs, 1.35 % on the Ally |
| [Cloth four numbers at a time](#cls) | `CLS` | On | partly | 4.0 to 2.0, 5.2 to 3.3 and 0.5 to 0.1 microseconds, outside the game |
| [No search for controllers in the game thread](#x1) | `X1` | On | partly | Removes a 3 to 9 ms wait about once per second |
| [Mission tasks fetched early](#gl1) | `GL1` | On | yes | Loads unchanged (25.3 to 26.4 s against 25.8) |
| [Meshlet pool counted once per call](#m1) | `M1` | Off | partly | Not measured on game 3.00.02 |
| [Hidden effects updated every second time](#e1) | `E1` | Off | yes | PC: -1.2 to -2.1 % |
| [Game logic follows the frame rate](#tg) | `TG` | Off | yes | PC 2: +3.3 %, +2.6 to 3.1 % in earlier runs |
| [Faster check of the texture grid](#gridfast) | `GridFast` | Off | yes | 0.660 to 0.382 ms where the check runs. No fps gain |
| [Logic thread helps while it waits](#charhelpwait) | `CharHelpWait` | Off | yes | No gain on PC 2 |
| [Texture grid objects fetched early](#gpf) | `GPF` | Rejected | partly | Same result on 4,000 grids. Never timed in the game |
| [Meshlet sums and locks](#mc) | `MC`, `MB` | Rejected | yes | PC: +0.70 % with 2.56 % noise. PC 2: -0.6 % |
| [Do not move the skin of characters out of sight](#skincull) | `SkinCull` | Rejected | yes | Their shadows froze |
| [No counting of references per part](#prs) | `PRS` | Rejected | yes | 6.87 against 6.78 cores: no gain |
| [Remember small tables](#parammemo) | `ParamMemo` | Rejected | yes | 7 freezes in 14 minutes |
| [Texture streaming on its own thread](#tsj) | `TSJ` | Rejected | yes | 3 of 3 starts failed |
| [Vertex copies on helper threads](#dvf) | `DVF` | Rejected | yes | PC 2: about 0 ms |
| [Loader gives its turn away when nothing changed](#mpy) | `MPY` | Rejected | yes | No gain at 8 processors on both PCs |
| [Skip objects of a few pixels](#smallobjects) | `SmallObjects` | Removed | yes | -0.41 % ±2.03 and +0.33 % ±0.87: nothing |
| [More early fetching](#cellprefetch) | `CellPrefetch`, `ChildListPrefetch` ... | Rejected | yes | At most 0.01 of a core |
| [More early fetching, untested](#stageprefetch) | `StagePrefetch`, `RingStampPrefetch` | Rejected | no | Never measured alone |
| [Skip unchanged search trees](#octreegate) | `OctreeGate` | Rejected | no | No result found |
| [Remember sight and sound rays](#occlmemo) | `OcclMemo`, `SoundOccMemo` | Rejected | partly | Same answers outside the game, never installed |
| [Sound rays without hand-over](#oci) | `OCI` | Rejected | yes | No gain |
| [Own loop for big copies](#mce) | `MCE` | Rejected | partly | 1.3 to 3.2 times faster outside the game, neutral on the Ally |
| [Look for PlayStation pads only on change](#hidpollonchange) | `HidPollOnChange` | Rejected | yes | About 0.04 of a core in one pair of runs |
| [Smaller copy per light](#lcp) | `LCP` | Rejected | no | Not measured |

**The Direct3D 12 command thread**

| Change | Key | State | Measured | Result |
|---|---|---|---|---|
| [Constants only sent when they changed](#cbn) | `CBN`, `CBT` ... | On | yes | PC 2: 38.2 to 44.3 fps (+15.9 %). PC +0.55 % and Ally -0.16 %: nothing |
| [Fewer fences while copying constants](#cbs) | `CBS` | Off | yes | No change on the PC |
| [Constants through system memory](#cbf) | `CBF`, `CBF_Queue` | Off | yes | PC: +2.8 % ±3.1, nothing. PC 2: -1.25 fps |
| [Remembers pipeline lookups](#pcm) | `PCM` | On | yes | PC 2: +0.5 % (38.55 to 38.73 fps, error 0.03) |
| [Asks the card for its progress less often](#gcv) | `GCV`, `FenceValueCache` | On | no | Not measured alone |
| [Small Direct3D clean-ups](#dxb) | `DXB` | On | no | Not measured |
| [Reuses equal texture tables](#srt) | `SRT` | Off | yes | PC 2: 53.78 to 54.44 fps (+1.2 %) |
| [Hands work over in smaller pieces](#kl_div) | `KL_Div` | Off | yes | PC 2: first +1.2 %, then 45.73 against 45.83 fps |
| [Sends the first command earlier](#dpw) | `DPW` | Off | no | Not measured |
| [Collects barriers](#barriers) | `Barriers` | Off | yes | PC: -7.1 % |
| [Cheaper barriers for Proton](#r2a) | `R2a` | Off | yes | Ally: once +4 %, later +0.08 % |
| [Barriers narrower than the rules allow](#r2b) | `R2b`, `GpuOpt.R1` | Off | no | Not measured |
| [Texture tiles mapped in groups](#tilebatch) | `TileBatch`, `TileGroup` | Off | yes | Ally: -11.5 % in a spread of 24.8 % |
| [Two frames at the same time](#frameoverlap) | `FrameOverlap`, `FO` ... | Off | yes | PC 2 +0.4 %, PC +0.5 %. And it can hang |
| [Better search in the pipeline tree](#btf) | `BTF` | Rejected | yes | No gain over PCM |
| [Compare and store in one go](#cbnfuse) | `CbnFuse`, `CBM` ... | Rejected | no | Never measured alone |
| [No lookup for an equal compute pipeline](#computepsoskip) | `ComputePsoSkip` | Rejected | partly | 559,879 equal cases outside the game |

**Graphics card, same picture**

| Change | Key | State | Measured | Result |
|---|---|---|---|---|
| [Effects on the async queue](#as) | `AS` | On | yes | PC 2: +2.4 % fps |
| [Two earlier ways](#as0) | `AS0`, `AS_Direct` | Off | yes | AS0: no gain. AS_Direct (rejected): -1.8 % |
| [Upload memory on the card](#gpuuploadheap) | `GpuUploadHeap` | On | no | Not measured alone |
| [Tells you when Resizable BAR is off](#rebarnotice) | `ReBarNotice` | On | yes | PC 2 after turning it on: card 27.2 to 19.1 ms, but only 36 to 38 fps |
| [Scene data copied to the card](#scenebufmirror) | `SceneBufMirror` | Off | yes | PC 2: +1.8 % fps |
| [Constants copied to the card](#cbvmirror) | `CbvMirror` | Off | yes | PC -8 to -12 %, PC 2 -30 % |
| [Faster culling shader](#mpc27) | `mpc27`, `FileSwap` ... | On | yes | PC: card 8.53 to 8.31 ms. Ally: this pass 0.71 to 0.33 ms |
| [Faster shadow depth shader](#ghdm) | `GHDM` | On | yes | PC: +0.37 % ±0.09. Ally: about +0.5 % |
| [Fog shader leaves early](#fogpar) | `fogpar` | Off | yes | Ally: +0.15 and +0.30 fps |
| [Fewer shadow tiles redrawn](#vsma) | `VSMA` | Off | yes | 0 tiles to save on both PCs |
| [Light, sky, fog and clouds updated less often](#lpvr) | `LPVR`, `SKYR` ... | Off | yes | PC: +0.010, +0.016, +0.023, +0.036 ms. No gain |
| [Smaller shadow map for fog](#esm1) | `ESM1` | Off | yes | PC 2: 0.00 ms |
| [Two bounce light passes in one](#gimerge) | `GIMerge` | Off | yes | PC: -10.3 % |
| [Skips the end of a culling pass](#mpcs) | `MPCS` | Off | partly | Estimated 0.05 to 0.1 ms on PC 2 |
| [Fight filter off](#skiprenewfilter) | `SkipRenewFilter` | Removed | yes | -0.46 % frame time (11.44 to 11.35 ms) |
| [Other rewritten shaders](#gi_121) | `GI_121`, `VCLOUD` ... | Rejected | yes | Bounce light on the Ally +0.89 ms. Clouds +1.1 % there. The rest within 0.03 ms or slower |
| [Blur shaders cut short](#sc) | `SC`, `mbtile` ... | Rejected | yes | The passes never ran in the test |
| [Skip the water ripple pass](#rippledecal) | `RippleDecal` | Rejected | yes | It costs 0.55 ms on the Ally, not the 1.92 first read |
| [Smaller numbers in the FSR 3 shaders](#fsr3_fp16) | `FSR3_fp16` | Rejected | no | Not measured |
| [Virtual shadow map refreshed in time steps](#vtr) | `VTR` | Rejected | yes | +0.3 %, noise |
| [Fewer moving shadows](#shadowmode) | `ShadowMode`, `ShadowKeep` | Rejected | yes | PC 2: +0.4 %. Ally: +2 to 3 % (37.4 to 38.4 fps) |

**Graphics card, lighter picture**

| Change | Key | State | Measured | Result |
|---|---|---|---|---|
| [World shading](#vrsceiling) | `VrsCeiling` | On | yes | Strength 4: PC +11 to +15 %, PC 2 +3.6 %, Ally +3 to +5 % |
| [Lighter World shading](#vrslight) | `VrsLight` | On | yes | PC: 3.35 % less frame time ±0.75 |
| [Shadow blur for several pixels](#vrsshadowblur) | `VrsShadowBlur` | Off | yes | PC: card -0.12 ms ±0.03 at level 1 |
| [World shading by itself on handhelds](#vrsauto) | `VrsAuto` | Removed | no | Became the start value |
| [Extra Performance presets](#preset) | `Preset` | Off | yes | Performance: PC +3.14 % ±0.08, Ally +3.48 %. Potato: PC +10.5 %, Ally +9.57 % |
| [Bounce light at lower resolution](#xgi) | `XGI` | Off | yes | PC +3.6 %, Ally +2.1 %. Card -0.40 and -0.47 ms on game 3.00.02 |
| [Coarser fog, or none](#xfog) | `XFOG`, `XFOGS` | Off | yes | PC +1.5 to +2.8 %, Ally +0.1 %. XFOGS only in a bundle that lost 3.6 % |
| [Contact shadows off](#xao) | `XAO` | Off | yes | PC +1.8 %, Ally +2.0 % |
| [Motion blur and depth of field off](#xpost) | `XPOST`, `CamEffectsOff` | Off | yes | PC +1.8 %, Ally +2.1 %. With bloom +6.7 % ±4 |
| [Simpler clouds](#xcld) | `XCLD` | Off | yes | PC -0.2 %, Ally +2.5 % |
| [Coarser far meshes](#xlod) | `XLOD`, `FarLod` | Off | yes | PC +3.8 % ±2.9 (not proven), Ally -0.4 % |
| [Less terrain detail](#xter) | `XTER` | Off | yes | PC: +0.6 % |
| [Sun shadow distance, shadow filter, particles](#xshd) | `XSHD`, `XSHF` ... | Off | yes | PC: 0.0, -0.1 and +0.1 % |
| [Reflections at half size](#xssr) | `XSSR` | Off | yes | PC: card -0.02 ms ±0.02, nothing |
| [Lower render size](#xres) | `XRES` | Off | yes | At 0.9: PC 109 to 116 fps, PC 2 50 to 53 |
| [Objects and grass closer](#renderdistance) | `RenderDistance` | Off | yes | At half: Ally +0.9 and +2.5 %, PC +0.7 and +9.7 %, one launch each |
| [Smaller or fainter particles](#particlesize) | `ParticleSize`, `ParticleVisibility` | Off | no | Not measured. Made for a clearer view, not for speed |
| [Sharpening](#xsharp) | `XSHARP`, `Sharpen` | Off | no | Not measured. No speed-up, it goes with the lower render size |
| [Light and clouds every second frame](#xhalf) | `XHALF`, `XHALF_Force` ... | Off | yes | PC 2: 66.5 against 65.0 and 66.0 fps. Ally +6.1 % in a bundle |
| [Effects at lower resolution](#xfxlow) | `XFXLOW` | Removed | yes | 2 to 3 % less card time ±1.5 |
| [Distance per kind of object](#rd_characters) | `RD_Characters`, `RD_Entities` ... | Rejected | no | Not measured |
| [Fixed low resolutions](#ultraperformance) | `UltraPerformance`, `ResolutionPreset` ... | Rejected | no | Not measured |
| [Shorter distance for grass and small props (old data edit)](#foliage) | `foliage` | Rejected | yes | 113.1 and 113.4 to 115.1 and 114.7 fps, inside launch noise |

**Game speed, delay and frame timing**

| Change | Key | State | Measured | Result |
|---|---|---|---|---|
| [Real speed below the frame cap](#vrr) | `VRR` | On | yes | Game speed 0.83 to 0.90 becomes 1.00. No extra fps |
| [Slow moments and shots in real time](#hitstopfix) | `HitStopFix`, `RealTick` | On | no | Not a speed-up. Not measured |
| [Enemy timers right at the 120 cap](#aitimer120) | `AiTimer120`, `GroupTimer120` ... | On | no | Not a speed-up |
| [Enemies think in every frame at the 120 cap](#fullrate120) | `FullRate120`, `AiStepReal` ... | Off | no | Not measured |
| [Fall back to 60 when 120 is out of reach](#tier120floor) | `Tier120Floor` | Off | no | Not measured |
| [Caps above 120](#maxfps) | `MaxFps` | Off | no | Not measured |
| [How many frames may wait for the card](#maxframelatency) | `MaxFrameLatency` | Off | no | Not measured |
| [Controller read at the start of a step](#ik) | `IK` | On | partly | Estimated 4 to 9 ms fresher |
| [Start the step as late as possible](#ls) | `LS`, `LS_MarginUs` | Rejected | yes | Ally: nothing on top of IK |
| [Keep variable refresh working](#vrrpresent) | `VrrPresent` | Off | partly | Estimated 7 ms less delay |
| [Turns the finished picture to the newest camera](#framewarp) | `FrameWarp` | Off | no | Not measured |
| [One steady timer setting](#tr) | `TR` | Off | yes | No change |
| [Lowers the resolution to hold your fps](#holdfps) | `HoldFps` | Removed | no | Not measured |

**Frame generation**

| Change | Key | State | Measured | Result |
|---|---|---|---|---|
| [Presenter sleeps](#fg) | `FG`, `FGOnWine` | On | yes | PC: 0.13 of a core on average over 6 launches, one the other way |
| [Next real frame starts earlier](#fgqueue) | `FgQueue` | On | yes | Ally: 18 to 27.5 real fps, delay 109 to 68 ms |
| [Does not wait for the interface twice](#fguiwait) | `FgUiWait` | On | yes | Ally: 22.9 to 23.3 real fps |
| [Generated frame beside the real one](#fgasync) | `FgAsync` | Off | yes | Ally: once 27.5 to 29.5 fps, later nothing |
| [Shorter exact wait](#fgspintrim) | `FgSpinTrim` | Off | yes | About 5 % of wake-ups on the PC came over 1 ms late |
| [Wait for the interface on the processor](#fgcpuwait) | `FgCpuWait` | Rejected | yes | 30.6 against 30.7 fps |
| [Own rhythm for generated frames](#fgpace) | `FgPace` | Rejected | yes | 57.3 to 36.7 fps |
| [Presenter at the highest priority](#f1tc) | `F1TC` | Rejected | yes | -1.3 % |
| [Wait on the compute queue](#fgcompwait) | `FgCompWait` | Rejected | yes | Missed its goal |
| [One copy less, earlier release](#fgonecopy) | `FgOneCopy`, `FgRelease` | Rejected | no | The Ally test never happened |

**Loading and streaming**

| Change | Key | State | Measured | Result |
|---|---|---|---|---|
| [Events reused for file reads](#ep) | `EP` | On for some PCs | yes | Ally: 96.0 to 47.3 s |
| [Plain reads under Proton](#sr) | `SR` | On for some PCs | yes | Ally: 47.25 to 38.45 s, with EP on |
| [All archives opened for plain reads](#sh) | `SH` | Off | yes | Ally: +10 % in one round, noise |
| [Read cache](#rc) | `RC` | On | no | Not measured alone |
| [Faster unpacking](#inflate) | `Inflate` | On | partly | 28.6 to 14.2 microseconds per piece, outside the game |
| [Loader threads step back](#fileloadprio) | `FileLoadPrio`, `FileLoadPrio_MaxCpus` ... | On for some PCs | yes | 4 cores, with KidstsCap: 72 and 56 freezes become 4 and 5 |
| [Loader threads stop spinning](#fileloadpoll) | `FileLoadPoll`, `PollFix` ... | On | yes | 4 cores: loader 0.30 to 0.04 cores, Continue 69 to 18 s |
| [Loaders wake when a step is done](#lw) | `LW` | On | yes | PC loads unchanged: 25.3 and 26.2 against 26.4 and 25.7 s |
| [Four loader loops sleep](#mlm) | `MLM`, `TSQ` ... | On | partly | MLM: that thread took 35 to 84 % of a core |
| [16 requests at a time instead of 10](#lc) | `LC` | Off | yes | Slower: 36.7 to 39.6 s against 34.4 to 36.9 |
| [File reads on own threads](#aq) | `AQ` | Off | yes | PC: a loss of 4.9 (the note gives no unit) |
| [More streaming workers](#tsy) | `TSY` | Off | no | Not measured. The code says it would not help |
| [Reads what the last load read](#pf) | `PF`, `PFThreads` ... | Off | yes | Ally: numbers were noise |
| [Models and textures load side by side](#pageload) | `PageLoad` | On | yes | PC 2: shrine travel 20.7 to 19.2 s |
| [Near houses and props first](#nearfirst) | `NearFirst` | Off | no | Not tried in the game |
| [More houses and props at a time](#propplaces) | `PropPlaces` | Off | partly | PC 2: nothing visible. The wait moves to the files |
| [More than 64 open archives](#openfilelimit) | `OpenFileLimit` | Off | no | Not tried in the game |
| [Keeps archives open](#filelinger) | `FileLinger` | Off | yes | PC 2: more freezes. Ally: neutral |
| [Shorter wait after a load](#shortloadend) | `ShortLoadEnd` | Off | partly | 1.7 to 0.5 s, estimated |
| [No logos at the start](#skipstartlogos) | `SkipStartLogos` | Off | yes | About 10 s per game start |
| [Shorter defeat screen](#shortdeath) | `ShortDeath` | Off | yes | 2.00 to 0.50 s, three deaths |
| [Closes the tip page by itself](#autocontinueload) | `AutoContinueLoad` | Off | no | Saves your button press, not loading |
| [Gives back memory after a load](#lm) | `LM`, `LM_Force` ... | Off | partly | Estimated 3 to 6 s on the Ally |
| [Boss in another world prepared early](#crossworldprewarm) | `CrossWorldPrewarm`, `CrossWorldPreload` ... | On | yes | PC 2: 27.4 s cold. 1.0 s after 27 s in the menu, at level 2 |
| [Frame limit while loading](#loadcap) | `LoadCap`, `LoadCapFps` | Removed | yes | Slower: 5.42 to 5.83 and 6.01 s |
| [Remembers open package files](#fdhandlecache) | `FdHandleCache` | Rejected | yes | Slow opens 79 to 3, freezes still 2 |
| [Keeps objects behind you loaded](#streamahead) | `StreamAhead` | Rejected | no | Not measured |
| [Texture uploads wait later, idle loader sleeps longer](#loaddefer) | `LoadDefer`, `RL` | Rejected | no | Not measured |

**Freezes on first use**

| Change | Key | State | Measured | Result |
|---|---|---|---|---|
| [Remembers pipelines between starts](#pj) | `PJ`, `PJH` ... | On | yes | PC: 81 to 43 built during play. No freeze to remove there |
| [Library for the start-up pipelines](#pl) | `PL`, `PL_MaxMB` | On | partly | No gain in frame time |
| [Closes a forgotten handle](#wl) | `WL` | On | partly | One leaked handle per frame |

**What the mods themselves cost**

| Change | Key | State | Measured | Result |
|---|---|---|---|---|
| [Finds game addresses before they are needed](#addressesahead) | `AddressesAhead` | On | partly | The first Boss Rush start froze for 159 to 342 ms, 6 of 6 |
| [No debug text to Windows](#skipdebugstring) | `SkipDebugString` | On | yes | Ally: 91 to 0.1 calls per second |
| [Log lines written by another thread](#logthread) | `LogThread` | On | partly | One write once held the game for 0.55 s |
| [No detour through the ASI loader](#iats) | `IATS` | On | yes | PC 2: -1.5 % processor use |
| [Input display not rebuilt in every frame](#inputhistcache) | `InputHistCache` | On | yes | 0.045 of a core with the display on |
| [Search for the boss Ki bar](#goldkilearn) | `GoldKiLearn` | Removed | yes | 0.30 to 0.35 ms per frame in Training fights |

## Waiting without spinning

A thread that waits can sleep until it is woken, or ask "done yet?" in a loop. The second way burns a processor core and gets nothing done. Nioh 3 does it in many places. [`Sleep(0)`](https://learn.microsoft.com/en-us/windows/win32/api/synchapi/nf-synchapi-sleep) does not help much: it only gives the turn away, and comes back at once when no other thread is waiting for that core. Microsoft names [`WaitOnAddress`](https://learn.microsoft.com/en-us/windows/win32/api/synchapi/nf-synchapi-waitonaddress) as more efficient than `Sleep` in a loop.

<a id="mw"></a>

### Meshlet wait sleeps

`MW`. **On.** PC held to 4 cores / 4 threads: +82 % fps. Flat on 4/8 and 6/12.

- The game: The main thread asks over and over whether the meshlet jobs are done. On 4 cores it takes the time those jobs need.
- The change: It waits on the job's own memory and is woken when the job ends.
- Result: PC limited to 4/4: +82 % fps. PC 2: -2.5 % pooled, inside noise. Later, in a set of six switches at a 60 fps cap: under 2 % processor time.
- Side effects: None known. A short check before sleeping exists for many-core PCs (WaitSpinUs, off).
- Source: comment in `Nioh3EngineFix.ini` (#185131); [fix-audit.md](fix-audit.md)

<a id="aw"></a>

### Worker task wait sleeps

`AW`. **On.** PC held to 4/4: +69 % fps. 6/12: first +11 %, later +2.5 %.

- The game: Culling and request loops wait for worker tasks with `Sleep(0)`.
- The change: They wait on the task itself.
- Result: 4/4: +69 %. 6/12: +11 % in the first run and about +2.5 % in a later one with drift: use the later one. PC 2 with MW: 62.5 to 56.8 fps, but in separate launches, which differ by 5 to 15 % there.
- Source: `Nioh3EngineFix.ini` (#185253); [fix-audit.md](fix-audit.md)

<a id="ax"></a>

### Two more waits, only on few cores

`AX`, `PD`. **On for some PCs.** 4/4: +13 % fps. 6 and more cores: about -3 %.

- The game: The meshlet sub-request join and the main thread's present queue also spin.
- The change: Both wait properly, but only when the game may use at most 4 processors (`FewCoresOnly = 1`).
- Result: 4/4: +13 % and far fewer stalls. 6 cores and up: about 3 % slower, hence the limit. 6 cores without extra threads was never tested.
- Source: `Nioh3EngineFix.ini` (#185491, #185936)

<a id="rd"></a>

### Renderer drain wait sleeps

`RD`. **On for some PCs.** Under 2 % processor time on 4 cores, fps unchanged.

- The game: The main thread spins until the renderer has emptied its queue.
- The change: A paired wait and wake. On only with 4 or fewer physical cores.
- Result: Taken out of a set of six at a 60 fps cap on 4 cores: under 2 % processor time, 59.5 fps both ways.
- Source: private note `per-hook-table.md` (#103799)

<a id="waitspinus"></a>

### Look briefly before sleeping

`WaitSpinUs`. **Off.** Not measured.

- The game: Going to sleep and waking costs time on PCs with free cores.
- The change: MW and AW check for up to 200 microseconds first, only while a processor is free.
- Why off: Never measured. Meant for the open question whether MW and AW cost PC 2 anything.
- Source: `Nioh3EngineFix.ini`; [fix-audit.md](fix-audit.md)

<a id="hv"></a>

### PlayStation pad vibration loop sleeps

`HV`. **On.** Frees most of a core while an effect plays.

- The game: With a PlayStation pad connected, the thread that plays the vibration effects never waits.
- The change: It sleeps 1 ms per round.
- Result: "Most of a CPU core" while an effect plays, from a profile. No fps comparison.
- Source: `Nioh3EngineFix.ini` (#165354)

<a id="w3"></a>

### Window message loop sleeps

`W3`. **On.** 0.25 to 0.6 of a core.

- The game: The loop that handles window messages never waits.
- The change: It sleeps until there is input or 1 ms has passed.
- Result: 0.25 to 0.6 of a core, from profiles. No fps comparison on its own.
- Source: private notes `cpu-profile.md`, `archive/readme-before-2026-10-11.md`

<a id="w3winesleep"></a>

### The same loop under Proton

`W3WineSleep`. **On.** About 24,000 wake-ups per second removed.

- The game: Under Wine the Windows-style wait came back after about 40 microseconds, so the loop still spun.
- The change: A real 1 ms sleep when there is no message.
- Result: About 24,000 wake-ups per second gone on the Ally. No fps figure.
- Source: private note `ally-report-2026-10-06.md`

<a id="r1_timeoutms"></a>

### Frame wait with a 2 ms timeout ([Patches] R1)

`R1_TimeoutMs`. **On for some PCs.** Ally: +0.26 % fps, noise.

- The game: The game asks the [frame latency signal](https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_3/nf-dxgi1_3-idxgiswapchain2-setmaximumframelatency) with a timeout of 0, again and again.
- The change: It waits up to 2 ms per round. On under Proton only.
- Result: Ally: +0.26 %, noise. It saves processor work, not frames.
- Source: private note `per-hook-table.md` (#67028)

<a id="l1"></a>

### Frame limiter sleeps

`L1`, `L1OnWine`. **On.** Ally with DS: 4.12 to 3.37 cores at a 30 fps cap.

- The game: The frame limiter fills the rest of a frame with `Sleep(0)`.
- The change: A high-resolution timer sleeps until 1 ms before the deadline. The last part stays as exact as before.
- Result: Only measured together with DS: Ally 4.12 to 3.37 cores at a 30 fps cap, power not lower. Waking 0.3 ms before the deadline missed the cap (59.71 fps), so it is 1 ms.
- Source: private note `per-hook-table.md` (#96130, #93702)

<a id="ds"></a>

### Main loop retry sleeps

`DS`. **On.** PC at a 60 fps cap: 5.27 to 4.98 cores. PC 2: no change.

- The game: Without a new logic frame the main loop spins for 1 ms and asks again.
- The change: It sleeps for most of that millisecond.
- Result: PC at 60 fps: -5.5 % processor use, 1 % low +4.5 %. Ally: 4.1 to 3.34 cores. PC 2: 8.27 both ways.
- Source: private note `per-hook-table.md` (#96036, #96341, #96365)

<a id="dq"></a>

### Main loop asks five times as often

`DQ`. **On.** No clear result.

- The game: A frame that is ready after 0.1 ms still waits out the full millisecond.
- The change: The loop looks again every 0.2 ms.
- Result: Taken out of a set of six on 4 cores: -4.0 % and +0.7 % processor time in two rounds. With AABB on PC 2: 49.2 to 49.3 fps.
- Source: private note `per-hook-table.md`

<a id="ds_adaptivewake"></a>

### DS learns how late its timer is

`DS_AdaptiveWake`. **Off.** No fps, more processor use.

- The change: Sleeps only when the wait is longer than the timer's usual lateness.
- Why off: No gain on the PC, and the main thread spins more.
- Source: `Nioh3EngineFix.ini` (#169820)

<a id="gf"></a>

### Graphics fence wait sleeps

`GF`. **On for some PCs.** Ally: main thread 85 % to 32 % busy, fps unchanged.

- The game: The game waits for the graphics card with `Sleep(0)`.
- The change: It asks Direct3D for an event and sleeps on it. On under Proton only.
- Result: Ally: main thread about 85 % to 32 % busy, fps the same, because the graphics card is the limit. The two Windows runs were both invalid.
- Source: [BENCHMARKS.md](BENCHMARKS.md) section (a)

<a id="w6"></a>

### Present wait sleeps

`W6`. **On.** Processor time, not frames. Old "+7 to +12 % fps" withdrawn.

- The game: The main thread spins until the last picture was handed over.
- The change: `WaitOnAddress` after a 50 microsecond look.
- Result: Ally: about 0.75 of a core freed. PC 2: 0.2 to 0.5 of a core. The old claim of +7 to +12 % fps on the Ally mixed in another setting and was withdrawn.
- Source: [BENCHMARKS.md](BENCHMARKS.md); private notes `cpu-hotspots-ally.md`, `perf-offkeys-retest-181693.md`

<a id="rwb"></a>

### Fewer wake-ups while a resource changes state

`RWb`. **On.** Not measured alone.

- The game: The waiting thread wakes a loader thread on every turn of its loop.
- The change: Once per 256 turns.
- Source: `Nioh3EngineFix.ini`

<a id="s1"></a>

### Pause in the end-of-frame spin

`S1`. **On.** Not measured.

- The change: Adds the processor's pause hint to the main thread's spin, so the other half of the core gets more room.
- Source: private note `per-hook-table.md`

<a id="j1"></a>

### Idle workers look without locking

`J1`. **On.** 4 cores at a 60 fps cap: 3.3 to 4.0 % less processor time.

- The game: Idle job threads poll their queues with locked reads, which take the cache line away from every other core.
- The change: Plain reads, same values.
- Result: Without it, processor time rose 4.0 and 3.3 % (PC held to 4 cores).
- Source: private note `per-hook-table.md` (#103509)

<a id="ns"></a>

### Pause in the empty job search

`NS`. **Off.** Not measured.

- The change: Workers that may not sleep pause and give their turn away while they find nothing.
- Why off: Changes the timing between threads and was never measured.
- Source: [fix-audit.md](fix-audit.md) part C

<a id="sjw"></a>

### Stage worker sleeps while it waits

`SJW`. **Off.** Not measured.

- The change: A wait of up to 2 ms per frame sleeps instead of asking.
- Why off: Not tried in the game yet.
- Source: `Nioh3EngineFix.ini`

<a id="loadonlycpufixes"></a>

### GF, W6 and RWb only during loads

`LoadOnlyCpuFixes`. **Off.** Not measured.

- Why off: Replaced by choosing per system instead.
- Source: [fix-audit.md](fix-audit.md) part A

<a id="fwp"></a>

### Park the wait for a frame

`FWP`. **Removed.** Not measured.

- The change: A job that spins for the frame wakes its helper once and then sleeps.
- Why gone: Never on by default and never measured. MW and AW cover the waits that matter.
- Source: private note `perf-off-inventory-171276.md`

<a id="coolcpu"></a>

### One switch for all sleeps

`CoolCpu`, `CpuWaitPreset`. **Rejected.** Not measured.

- The change: Bundled wider sleep margins for people whose processor runs hot.
- Why not: The single fixes became defaults instead.
- Source: commit 4e4ba22c9

<a id="sn"></a>

### Real sleep in the end-of-frame drain

`SN`, `DN`. **Rejected.** At most +0.7 to 1 %.

- The change: After 200 microseconds of spinning the main thread naps until the queue is empty.
- Why not: On this path every microsecond of late waking costs a frame. No useful gain.
- Source: [fps-threads.md](fps-threads.md); private note `weakcpu-148792.md`

<a id="capsleep"></a>

### Sleep at the frame cap

`CapSleep`. **Rejected.** The same as L1.

- Why not: It turned out to be L1 a second time.
- Source: commit f70dd736d

<a id="precisewait"></a>

### Exact timer for MW and AW

`PreciseWait`. **Rejected.** At most 0.03 ms per frame to win.

- Why not: The wait it shortens is too small.
- Source: [fix-audit.md](fix-audit.md) part A

<a id="ringfullwait"></a>

### Sleep on a full command ring, pause between retries

`RingFullWait`, `CasPause`. **Rejected.** Only started in a bundle.

- Why not: Unfinished: one bundled start, never measured alone, and they change waits between threads.
- Source: commit d1efaab24; [fix-audit.md](fix-audit.md) part B

<a id="cachewaitskip"></a>

### Skip a cache wait

`CacheWaitSkip`. **Rejected.** The code never runs in play.

- Source: [fix-audit.md](fix-audit.md) part A

## Job system, thread pools and priorities

The game runs about 140 worker threads and wakes them up to 10,000 times per second (private note `ally-report-2026-10-06.md`). Windows always [runs the thread with the higher priority first](https://learn.microsoft.com/en-us/windows/win32/procthread/scheduling-priorities), so a busy helper with a high priority can hold up the thread that makes the frame.

<a id="kidstscap"></a>

### Pools sized for the cores the game may use

`KidstsCap`. **On.** Helps on 4 cores only together with FileLoadPrio.

- The game: The game sizes its pools by the cores in the PC, not by the cores it is allowed to use.
- The change: Uses the allowed number. Nothing changes on a PC where the game may use all cores.
- Result: Alone on 4/4 it was worse (58 and 173 freezes of 250 ms or more against 56 and 72). With FileLoadPrio: 4 and 5.
- Source: private note `walk-hitch-fix-102935.md` (commit 8e2a5e4d8)

![four core walking](perf-charts/four-core-walking.svg)

<a id="wk"></a>

### No wake-up without work

`WK`. **On.** Skips 0.3 % of wake-ups on the Ally.

- The change: A worker is not woken when no queue holds a job.
- Source: private note `worker-power.md`

<a id="wg"></a>

### One wake-up at a time

`WG`. **On.** PC: -4.9 % standing, -5.5 % moving, in separate launches.

- The game: After a load, pools get storms of wake-ups for the same job.
- The change: No second wake-up while a woken worker is still on its way.
- Result: The one separate test was a loss, but from separate launches, so it proves little. In steady play it skips 0.05 % of wake-ups. A proper test is still open.
- Side effects: A job can start a moment later.
- Source: [perf-ideas.md](perf-ideas.md); [perf-ideas-pc2.md](perf-ideas-pc2.md)

<a id="wg_auto"></a>

### Gate only when all cores are busy

`WG_Auto`. **Off.** Not measured.

- Source: `Nioh3EngineFix.ini`

<a id="ed"></a>

### Empty effect workers stay asleep

`ED`. **On.** Not measured.

- The change: Effect workers whose list is empty are neither woken nor waited for.
- Source: private note `per-hook-table.md`

<a id="wf"></a>

### Wake the worker that got the job

`WF`. **On.** Not measured.

- The change: Pools are searched from worker 0 up, because worker 0 receives the job.
- Source: `Nioh3EngineFix.ini`

<a id="j2"></a>

### More plain reads instead of locked ones

`J2`, `LRL`. **On.** LRL: about 0.0002 of a core.

- The change: 10 reads in the scheduler and 2 in the object update.
- Source: `Nioh3EngineFix.ini`; commit 56f3f85ef

<a id="lk"></a>

### 18 plain reads in worker code

`LK`. **On.** Only in bundles: noise.

- Result: PC with J1, WG and MW: +2.2 % fps, noise. One fight with MW and WG: 86.11 to 83.05 fps.
- Source: private note `per-hook-table.md`

<a id="ma"></a>

### 25 plain reads on the main thread

`MA`. **On.** +1.43 % and -2.48 %: noise.

- Source: private note `run7-analysis.md`

<a id="m2"></a>

### Meshlet page maps read without locks

`M2`. **On.** PC 2: +1.3 % fps inside a 30 % spread.

- Source: private note `response-to-nioh3fix-review-3645.md`

<a id="m2s"></a>

### Smaller version of M2

`M2S`. **Off.** Mixed: +5.1 % and -3.6 % processor time without it.

- Why off: M2 replaced it.
- Source: private note `per-hook-table.md` (#104107)

<a id="hybridpin"></a>

### Fast and slow Intel cores

`HybridPin`. **On.** Never measured: we have no such processor.

- The game: The game has code that sorts its threads onto fast and slow cores, and does not use it.
- The change: Turns it on. Does nothing on processors with equal cores.
- Side effects: Loading work goes to the slow cores.
- Source: [fix-audit.md](fix-audit.md)

<a id="priofix"></a>

### Spinning pools at normal priority

`PrioFix`. **On for some PCs.** Not measured alone.

- The change: Eight pools that spin at the highest priority drop to normal. Only with 4 or fewer physical cores.
- Source: `Nioh3EngineFix.ini`

<a id="workercap"></a>

### Fewer workers on handhelds

`WorkerCap`. **Off.** Not measured.

- Why off: For people who want to trade speed for battery. It slows down desktops.
- Source: [fix-audit.md](fix-audit.md) part A

<a id="p12"></a>

### Three more workers on small processors

`P12`. **Off.** No gain on the PC, +0.2 % on PC 2.

- Why off: The Ally gave +36.8 % on one screen and -5.3 % on another, which cannot both be true.
- Source: [BENCHMARKS.md](BENCHMARKS.md); private note `default-on-candidates-20261023.md`

<a id="meshletcap"></a>

### Fewer meshlet threads

`MeshletCap`. **Off.** Four threads were not better in anything.

- The change: At most N threads answer meshlet requests. The mod shipped 4 for a while.
- Result: See the chart. The starts of one value differ as much as the values do.
- Why off: No reason for the 4 was ever written down, so the game's own number is back.
- Source: [fps-threads.md](fps-threads.md) section 2

![meshlet cap](perf-charts/meshlet-cap.svg)

<a id="poolconsolidate"></a>

### Eleven pools become two

`PoolConsolidate`. **Off.** Froze the game for players.

- Why off: On 4 cores the merged loading pool could wait for itself.
- Source: `Nioh3EngineFix.ini` (GH #269)

<a id="pfg"></a>

### Bigger job portions

`PFG`. **Off.** At most 0.008 of a core to win.

- Source: [fix-audit.md](fix-audit.md) part A

<a id="rtp"></a>

### Render threads first

`RTP`. **Off.** PC 2: +0.1 %.

- The change: Raises the priority of the threads that make the frame.
- Why off: No gain.
- Source: private note `cpu-bound-midrange.md`

<a id="mrp"></a>

### Meshlet workers at the highest priority

`MRP`. **Rejected.** PC: -2.5 % fps.

- Source: private note `perf-148045.md`

<a id="framestepearly"></a>

### Release the frame step early

`FrameStepEarly`. **Rejected.** Never started.

- Why not: Unfinished: reviewed, but the planned test on PC 2 did not happen.
- Source: commit 84bfd5209; [fix-audit.md](fix-audit.md) part B

<a id="e2"></a>

### Hidden effects on their own pool

`E2`. **Rejected.** Not measured.

- Source: settings history of the test branches

<a id="skipinlinepool"></a>

### No throw-away threads per area

`SkipInlinePool`. **Rejected.** Not measured.

- The game: Loading an area makes and ends 28 threads that are not needed.
- Why not: Unfinished.
- Source: commit 2473b0076; [fix-audit.md](fix-audit.md) part C

<a id="cpu_spec_class"></a>

### Old launch scripts

`CPU_SPEC_CLASS`, `PhysicsThreads`. **Rejected.** 115.9 to 111.9 and 112.8 fps; physics threads 112.6 against 113.3.

- The change: Told the game it runs on a stronger processor; gave physics 4 threads.
- Why not: No gain.
- Source: private note `archive/readme-before-2026-10-11.md`

## The same result with less processor work

These replace a slow piece of the game's code with a faster one that gives the same answer. Most were compared with the game's own function on recorded or random inputs, outside the game.

<a id="w1"></a>

### No reading back from upload memory

`W1`, `W2`. **On.** 11 to 22 % of the main thread before the fix.

- The game: The game clears and fills [upload memory](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/ne-d3d12-d3d12_heap_type) with instructions that read before they write. Microsoft: the address of such memory is "commonly not efficient for CPU reads".
- The change: Plain writes, same bytes.
- Result: The share comes from a profile. With the frame timing fix and the sleeps, by the old scripts: 102.2 to 103.5 and 99.5 to 103.2 fps on the PC. Never measured alone.
- Source: [BENCHMARKS.md](BENCHMARKS.md) section (a)

<a id="w1b"></a>

### The same for letters

`W1B`. **On.** PC 2: +0.1 % fps.

- Result: 120 to 25 nanoseconds per row of a letter outside the game, nothing to see in it.
- Source: private note `cpu-bound-midrange.md`

<a id="uq"></a>

### Interface built in normal memory

`UQ`, `UiQuadMirror`, `UQS`. **On.** 95 to 6 microseconds per 200 elements, outside the game.

- The game: The game reads four bytes per interface element back from upload memory.
- The change: Builds the vertices in normal memory and copies them once. The first version, `UiQuadMirror`, copied the whole buffer and gained nothing; `UQ` copies only what was filled.
- Result: Only measured outside the game.
- Source: commit 57f0d6390; [fix-audit.md](fix-audit.md); private note `perf-off-inventory-171276.md`

<a id="kibarfastwalk"></a>

### Faster search for the boss Ki bar

`KiBarFastWalk`. **Removed.** Reading the slow buffer cost more than it saved.

- Why gone: `UQ` made it pointless.
- Source: [fix-audit.md](fix-audit.md) part B

<a id="rpa"></a>

### Render settings copied in bigger pieces

`RPA`. **On.** Estimated 0.07 to 0.1 ms per frame on the Ally.

- Result: Bit-exact in 300,000 random calls. Not measured in the game.
- Source: `Nioh3EngineFix.ini`

<a id="b"></a>

### Faster search in the draw list

`B`. **On.** PC: -0.11 %, nothing. Old "+5 %" is wrong.

- Source: [BENCHMARKS.md](BENCHMARKS.md) section (a)

<a id="pp"></a>

### Page count every fourth frame

`PP`. **On.** PC: +0.13 and +0.92 %, noise. Old "+2.9 %" withdrawn.

- The game: The main thread counts all used pages of the texture pool in every frame.
- Result: Ally with P1E7: +6.0 %, one pair of runs.
- Source: [BENCHMARKS.md](BENCHMARKS.md); private note `perf-offkeys-retest-181693.md` (#170557)

<a id="fpc"></a>

### Material lookups kept for a frame

`FPC`. **On.** Not measured.

- Source: private note `parallel-drawprep.md`

<a id="aabb"></a>

### Body boxes four numbers at a time

`AABB`. **On.** PC 2: 47.84 to 47.37 fps, noise; about half a core less.

- Result: Two notes disagree about the processor time on PC 2. Ally: 35.9 to 31.6 fps in one single run, where the graphics card was the limit.
- Source: private note `per-hook-table.md` (#37074, #68394)

<a id="bpo"></a>

### Body part rotations remembered

`BPO`. **On.** Estimated 0.12 to 0.25 ms per logic step.

- Source: private note `bounds-partobbs.md`

<a id="mq"></a>

### Bone matrices four numbers at a time

`MQ`. **On for some PCs.** PC: +0.3 to +0.7 %, both runs invalid. On under Proton only.

- Result: Outside the game 10.3 to 4.6 nanoseconds per call, but 10.1 to 12.5 when the input was written just before. No difference in 80 million results.
- Source: [fix-audit.md](fix-audit.md)

<a id="c419"></a>

### One locked write instead of four

`C419`. **On.** PC 2: +0.5 %.

- The game: Each active meshlet entry is changed with 3 to 4 locked writes per frame.
- The change: One when something changed, none otherwise.
- Source: `Nioh3EngineFix.ini` (#169586)

<a id="cp"></a>

### Fetch the next object early

`CP`, `SPF`. **On.** Ally with DL: 29.43 to 29.78 fps, noise.

- The change: Collision and stage workers ask for the next object's memory before they need it.
- Source: private note `per-hook-table.md`

<a id="dl"></a>

### No search whose answer is thrown away

`DL`. **On.** Estimated 0.01 of a core.

- Result: 80,000 searches per second skipped. It was off for a while because of one bad run.
- Source: [fix-audit.md](fix-audit.md)

<a id="pt1"></a>

### One lock per texture instead of one per tile

`PT1`. **On.** PC: +0.3 %, noise.

- Source: private note `pc-keep-candidates.md`

<a id="p1e7"></a>

### Next texture fetched early

`P1E7`. **On.** No clear signal.

- Result: On 4 cores 5.19 cores with it and 5.04 without, one odd window.
- Source: private note `per-hook-table.md` (#104197)

<a id="sfa"></a>

### Three small cuts in the object update

`SFA`, `SFB`, `OPF`. **On.** Not measured in the game.

- The change: Builds small records in registers instead of memory, and fetches the next object early.
- Source: `Nioh3EngineFix.ini`

<a id="vst"></a>

### Shadow tiles and page countdowns

`VST`, `MPT`. **On.** Not measured in the game.

- The change: Tests four triangles of a shadow tile at once; works out the length of a countdown once, not per page.
- Source: `Nioh3EngineFix.ini`

<a id="pgr"></a>

### Closed menus do not ask for a pause

`PGR`. **On.** The question costs 0.5 to 0.8 % of the logic thread on the PCs, 1.35 % on the Ally.

- The game: Every closed menu page walks 245 slots in every step to ask whether the game is paused.
- Source: [perf-ideas-pc2.md](perf-ideas-pc2.md)

<a id="cls"></a>

### Cloth four numbers at a time

`CLS`. **On.** 4.0 to 2.0, 5.2 to 3.3 and 0.5 to 0.1 microseconds, outside the game.

- Source: commit 3e7247b9b

<a id="x1"></a>

### No search for controllers in the game thread

`X1`. **On.** Removes a 3 to 9 ms wait about once per second.

- The game: The game asks for the state of empty controller slots. Microsoft: ["don't call XInputGetState for an 'empty' user slot every frame"](https://learn.microsoft.com/en-us/windows/win32/xinput/getting-started-with-xinput), because each question searches the devices.
- The change: A thread of the mod looks for new controllers.
- Result: Before the fix the frame next to the search took 12 ms instead of 8.3. There is no recording with the fix yet.
- Source: [fix-audit.md](fix-audit.md)

<a id="gl1"></a>

### Mission tasks fetched early

`GL1`. **On.** Loads unchanged (25.3 to 26.4 s against 25.8).

- Source: private note `loading-bottleneck.md`

<a id="m1"></a>

### Meshlet pool counted once per call

`M1`. **Off.** Not measured on game 3.00.02.

- The game: Request workers add up the whole page pool for every portion of work.
- Result: Outside the game 30 to 34 against 4 microseconds with 128 nodes. The older version gave +0.1 %.
- Why off: The old one could use a stale sum. The new one waits for its test.
- Source: [perf-ideas.md](perf-ideas.md)

<a id="e1"></a>

### Hidden effects updated every second time

`E1`. **Off.** PC: -1.2 to -2.1 %.

- Side effects: Effects that come back into view can lag behind for a moment.
- Why off: Changes the picture and saves at most 0.017 of a core.
- Source: [fix-audit.md](fix-audit.md)

<a id="tg"></a>

### Game logic follows the frame rate

`TG`. **Off.** PC 2: +3.3 %, +2.6 to 3.1 % in earlier runs.

- The change: Fewer logic steps when the PC cannot show them.
- Why off: It changes how the game plays.
- Source: private note `cpu-bound-midrange.md`

![pc2 same launch](perf-charts/pc2-same-launch.svg)

<a id="gridfast"></a>

### Faster check of the texture grid

`GridFast`. **Off.** 0.660 to 0.382 ms where the check runs. No fps gain.

- Why off: Both test cards never reached the limit where it would matter. Cards with 8 GB might.
- Source: [fix-audit.md](fix-audit.md) part B

<a id="charhelpwait"></a>

### Logic thread helps while it waits

`CharHelpWait`. **Off.** No gain on PC 2.

- Source: private note `perf-off-inventory-171276.md`

<a id="gpf"></a>

### Texture grid objects fetched early

`GPF`. **Rejected.** Same result on 4,000 grids. Never timed in the game.

- Why not: Unfinished.
- Source: commit ad438d8a0; [fix-audit.md](fix-audit.md) part C

<a id="mc"></a>

### Meshlet sums and locks

`MC`, `MB`. **Rejected.** PC: +0.70 % with 2.56 % noise. PC 2: -0.6 %.

- Source: [perf-ideas.md](perf-ideas.md); [fps-threads.md](fps-threads.md)

<a id="skincull"></a>

### Do not move the skin of characters out of sight

`SkinCull`. **Rejected.** Their shadows froze.

- Source: [fps-threads.md](fps-threads.md)

<a id="prs"></a>

### No counting of references per part

`PRS`. **Rejected.** 6.87 against 6.78 cores: no gain.

- Source: [fix-audit.md](fix-audit.md) part A

<a id="parammemo"></a>

### Remember small tables

`ParamMemo`. **Rejected.** 7 freezes in 14 minutes.

- Source: [fix-audit.md](fix-audit.md) part A

<a id="tsj"></a>

### Texture streaming on its own thread

`TSJ`. **Rejected.** 3 of 3 starts failed.

- Source: [fix-audit.md](fix-audit.md) part A

<a id="dvf"></a>

### Vertex copies on helper threads

`DVF`. **Rejected.** PC 2: about 0 ms.

- Source: commit 9e7a93415

<a id="mpy"></a>

### Loader gives its turn away when nothing changed

`MPY`. **Rejected.** No gain at 8 processors on both PCs.

- Source: commit 5882df7dd; private note `cpu-4core-breakdown-189822.md`

<a id="smallobjects"></a>

### Skip objects of a few pixels

`SmallObjects`. **Removed.** -0.41 % ±2.03 and +0.33 % ±0.87: nothing.

- Why gone: Only 2 to 4 objects per frame were small enough.
- Source: [fps-threads.md](fps-threads.md) section 1

<a id="cellprefetch"></a>

### More early fetching

`CellPrefetch`, `ChildListPrefetch`, `ChildPrefetch`. **Rejected.** At most 0.01 of a core.

- Source: [fix-audit.md](fix-audit.md) part A

<a id="stageprefetch"></a>

### More early fetching, untested

`StagePrefetch`, `RingStampPrefetch`. **Rejected.** Never measured alone.

- Why not: Unfinished.
- Source: commit d52f1278c; [fix-audit.md](fix-audit.md) part B

<a id="octreegate"></a>

### Skip unchanged search trees

`OctreeGate`. **Rejected.** No result found.

- Source: commit 7a88ea392

<a id="occlmemo"></a>

### Remember sight and sound rays

`OcclMemo`, `SoundOccMemo`. **Rejected.** Same answers outside the game, never installed.

- Source: commits f87b68153 and c2086381a

<a id="oci"></a>

### Sound rays without hand-over

`OCI`. **Rejected.** No gain.

- Source: [fix-audit.md](fix-audit.md) part A

<a id="mce"></a>

### Own loop for big copies

`MCE`. **Rejected.** 1.3 to 3.2 times faster outside the game, neutral on the Ally.

- Why not: Unfinished: made for game 2.02 only.
- Source: commit 22e4b3a44; [fix-audit.md](fix-audit.md) part B

<a id="hidpollonchange"></a>

### Look for PlayStation pads only on change

`HidPollOnChange`. **Rejected.** About 0.04 of a core in one pair of runs.

- Why not: It would have to notice every plug and unplug itself.
- Source: [fix-audit.md](fix-audit.md) part A

<a id="lcp"></a>

### Smaller copy per light

`LCP`. **Rejected.** Not measured.

- Source: commit e657c3722

## The Direct3D 12 command thread

One thread turns the game's draw list into Direct3D commands. On PC 2 it is busy 78 % of the time and the main thread waits about 6.1 ms per frame for it (private note `cpu-bound-midrange.md`). Less work here is a faster frame on such a PC.

<a id="cbn"></a>

### Constants only sent when they changed

`CBN`, `CBT`, `CBS_Fence`. **On.** PC 2: 38.2 to 44.3 fps (+15.9 %). PC +0.55 % and Ally -0.16 %: nothing.

- The game: For every draw the game sends all constants to the card again, also when nothing changed.
- The change: Compares first and skips equal ones. An equal table is reused.
- Result: PC 2 has its card behind a link of about 0.8 GB/s, so this is a worst case and not a typical PC.
- Source: [BENCHMARKS.md](BENCHMARKS.md) section (a)

![constant upload](perf-charts/constant-upload.svg)

<a id="cbs"></a>

### Fewer fences while copying constants

`CBS`. **Off.** No change on the PC.

- Source: [BENCHMARKS.md](BENCHMARKS.md) section (d)

<a id="cbf"></a>

### Constants through system memory

`CBF`, `CBF_Queue`. **Off.** PC: +2.8 % ±3.1, nothing. PC 2: -1.25 fps.

- Source: [BENCHMARKS.md](BENCHMARKS.md) section (d); [fix-audit.md](fix-audit.md) part B

<a id="pcm"></a>

### Remembers pipeline lookups

`PCM`. **On.** PC 2: +0.5 % (38.55 to 38.73 fps, error 0.03).

- The game: The thread searches a tree of about 17,000 pipelines for every draw.
- The change: Remembers the last answers: 98.3 % hits.
- Source: private note `cpu-bound-midrange.md` section 5

![pc2 same launch](perf-charts/pc2-same-launch.svg)

<a id="gcv"></a>

### Asks the card for its progress less often

`GCV`, `FenceValueCache`. **On.** Not measured alone.

- The change: Uses the last answer while that is new enough. First built as `FenceValueCache`.
- Source: `Nioh3EngineFix.ini`; [fix-audit.md](fix-audit.md) part B

<a id="dxb"></a>

### Small Direct3D clean-ups

`DXB`. **On.** Not measured.

- The change: Sends several clears, copies and [barriers](https://learn.microsoft.com/en-us/windows/win32/direct3d12/using-resource-barriers-to-synchronize-resource-states-in-direct3d-12) in one call where they already stand side by side.
- Source: `Nioh3EngineFix.ini`

<a id="srt"></a>

### Reuses equal texture tables

`SRT`. **Off.** PC 2: 53.78 to 54.44 fps (+1.2 %).

- Result: 6 windows each way without overlap, on game 2.02.
- Why off: Not repeated on game 3.00.02 yet. A good candidate.
- Source: [perf-ideas-pc2.md](perf-ideas-pc2.md)

<a id="kl_div"></a>

### Hands work over in smaller pieces

`KL_Div`. **Off.** PC 2: first +1.2 %, then 45.73 against 45.83 fps.

- Why off: The gain did not come back.
- Source: [fix-audit.md](fix-audit.md) part B

<a id="dpw"></a>

### Sends the first command earlier

`DPW`. **Off.** Not measured.

- The change: The command thread starts before the main thread waits for the last present.
- Source: `Nioh3EngineFix.ini`

<a id="barriers"></a>

### Collects barriers

`Barriers`. **Off.** PC: -7.1 %.

- The game: The game sends most [barriers](https://learn.microsoft.com/en-us/windows/win32/direct3d12/using-resource-barriers-to-synchronize-resource-states-in-direct3d-12) one by one. Microsoft advises batching them "wherever possible".
- The change: Holds them back and sends them together.
- Why off: Watching every command costs the thread more than the batching saves the card.
- Source: [BENCHMARKS.md](BENCHMARKS.md) section (a)

<a id="r2a"></a>

### Cheaper barriers for Proton

`R2a`. **Off.** Ally: once +4 %, later +0.08 %.

- Why off: The gain did not come back.
- Source: private note `per-hook-table.md` (#67028)

<a id="r2b"></a>

### Barriers narrower than the rules allow

`R2b`, `GpuOpt.R1`. **Off.** Not measured.

- Why off: Direct3D does not guarantee the result.
- Source: [fix-audit.md](fix-audit.md) part A

<a id="tilebatch"></a>

### Texture tiles mapped in groups

`TileBatch`, `TileGroup`. **Off.** Ally: -11.5 % in a spread of 24.8 %.

- Why off: One run that proves nothing. Open.
- New, `[Patches] TileGroup = 1` (the same as `TileBatch = 3`): groups across textures too. Outside the game (RX 9070, pages swapped between 32 textures) a page cost 2 instead of 30 to 34 microseconds of processor time. Not tried in the game.
- Source: [fix-audit.md](fix-audit.md) part B, `mod/perf/tilestats.h`

<a id="frameoverlap"></a>

### Two frames at the same time

`FrameOverlap`, `FO`, `FO_Pct`, `FO_PPWait`, `FO_EfxLag`, `FO_Defer98`. **Off.** PC 2 +0.4 %, PC +0.5 %. And it can hang.

- The change: The next frame starts while the last one is still being sent.
- Result: The often quoted +11.74 % came from a test with an artificial 8 ms delay. It is not a gain.
- Side effects: Hung on the 20th scene change in a test build.
- Source: [BENCHMARKS.md](BENCHMARKS.md) section (d)

<a id="btf"></a>

### Better search in the pipeline tree

`BTF`. **Rejected.** No gain over PCM.

- Source: commit 0d5ae6fcf

<a id="cbnfuse"></a>

### Compare and store in one go

`CbnFuse`, `CBM`, `RPF`. **Rejected.** Never measured alone.

- Why not: Unfinished: only started inside a bundle, or left on its branch.
- Source: commit 0c74014ff; [fix-audit.md](fix-audit.md) part B

<a id="computepsoskip"></a>

### No lookup for an equal compute pipeline

`ComputePsoSkip`. **Rejected.** 559,879 equal cases outside the game.

- Why not: Unfinished.
- Source: commit 809bc9bfc; [fix-audit.md](fix-audit.md) part B

## Graphics card, same picture

<a id="as"></a>

### Effects on the async queue

`AS`. **On.** PC 2: +2.4 % fps.

- The game: The game can run some effects beside the rest of the frame, but uses that only on NVIDIA cards.
- The change: Turns it on for the first slot on other cards. Refused on Intel cards.
- Result: PC 2: +2.4 %, switched live. PC: 0.133 ms in a test outside the game. Never tried on an NVIDIA card with the mod.
- Source: `Nioh3EngineFix.ini` (#172002); private note `gpu-async-wins.md`

<a id="as0"></a>

### Two earlier ways

`AS0`, `AS_Direct`. **Off.** AS0: no gain. AS_Direct (rejected): -1.8 %.

- Why off: `AS` replaced both.
- Source: private notes `pc-keep-candidates.md`, `perf-open-audit-180061.md`

<a id="gpuuploadheap"></a>

### Upload memory on the card

`GpuUploadHeap`. **On.** Not measured alone.

- The game: The card reads data of every frame from system memory. An upload heap ["does not experience the maximum amount of bandwidth for the GPU"](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/ne-d3d12-d3d12_heap_type).
- The change: Puts it in the card's own memory where Resizable BAR allows it, with a limit.
- Side effects: Uses 1 to 4 GB of card memory at most. Cards with 8 GB were not tested.
- Source: `Nioh3EngineFix.ini`; [fix-audit.md](fix-audit.md)

<a id="rebarnotice"></a>

### Tells you when Resizable BAR is off

`ReBarNotice`. **On.** PC 2 after turning it on: card 27.2 to 19.1 ms, but only 36 to 38 fps.

- The change: One message. You turn it on in the BIOS yourself.
- Result: The old "+35 % fps" was worked out from the card's time. Measured was +6 %, because the processor became the limit.
- Source: [BENCHMARKS.md](BENCHMARKS.md) section (b)

<a id="scenebufmirror"></a>

### Scene data copied to the card

`SceneBufMirror`. **Off.** PC 2: +1.8 % fps.

- The change: For PCs without Resizable BAR.
- Why off: Never decided on a PC that needs it.
- Source: private note `per-hook-table.md` (#96199); [fix-audit.md](fix-audit.md) part B

<a id="cbvmirror"></a>

### Constants copied to the card

`CbvMirror`. **Off.** PC -8 to -12 %, PC 2 -30 %.

- Why off: The copies cost more than the slow reads.
- Source: [fix-audit.md](fix-audit.md) part A

<a id="mpc27"></a>

### Faster culling shader

`mpc27`, `FileSwap`, `ShaderFiles`. **On.** PC: card 8.53 to 8.31 ms. Ally: this pass 0.71 to 0.33 ms.

- The change: One loop reads its value once instead of per lane. The original file is kept and put back when the mod goes off.
- Source: `Nioh3FpsShaders.ini`

<a id="ghdm"></a>

### Faster shadow depth shader

`GHDM`. **On.** PC: +0.37 % ±0.09. Ally: about +0.5 %.

- The game: The game reduces a depth picture with a slow shader.
- Result: The old figures (+3 %, +11 %, +6.4 to +8.7 %) came from separate launches and were withdrawn.
- Source: [BENCHMARKS.md](BENCHMARKS.md) section (a)

<a id="fogpar"></a>

### Fog shader leaves early

`fogpar`. **Off.** Ally: +0.15 and +0.30 fps.

- Why off: An extra file for people who want it. The full rewrite of the fog shader was 0.33 to 0.54 ms slower and is gone.
- Source: private note `gpu-fog-rewrite.md`

<a id="vsma"></a>

### Fewer shadow tiles redrawn

`VSMA`. **Off.** 0 tiles to save on both PCs.

- Source: private note `same-look-package.md`

<a id="lpvr"></a>

### Light, sky, fog and clouds updated less often

`LPVR`, `SKYR`, `FOGT`, `CLDR`. **Off.** PC: +0.010, +0.016, +0.023, +0.036 ms. No gain.

- Side effects: The fog change was visible.
- Source: private note `same-look-package.md`

<a id="esm1"></a>

### Smaller shadow map for fog

`ESM1`. **Off.** PC 2: 0.00 ms.

- Side effects: Light shafts a little softer.
- Source: [fix-audit.md](fix-audit.md)

<a id="gimerge"></a>

### Two bounce light passes in one

`GIMerge`. **Off.** PC: -10.3 %.

- Source: [fix-audit.md](fix-audit.md) part A

<a id="mpcs"></a>

### Skips the end of a culling pass

`MPCS`. **Off.** Estimated 0.05 to 0.1 ms on PC 2.

- Why off: Needs a shader file that is not part of the mod.
- Source: private note `meshlet-frontend.md`

<a id="skiprenewfilter"></a>

### Fight filter off

`SkipRenewFilter`. **Removed.** -0.46 % frame time (11.44 to 11.35 ms).

- Why gone: It wrote to the wrong fields in every release and did nothing. Repaired, it saved next to nothing.
- Source: [fps-gpu.md](fps-gpu.md); commit b22268740

<a id="gi_121"></a>

### Other rewritten shaders

`GI_121`, `VCLOUD`, `VCloudFast`, `lodu`, `mpc`, `MPC23`, `mshlod`, `WDO14`, `WDO28`, `wdoblur`, `TOONEDGE2`, `MSV`, `DVS`, `MeshletVsFast`. **Rejected.** Bounce light on the Ally +0.89 ms. Clouds +1.1 % there. The rest within 0.03 ms or slower.

- The change: Same picture, other code. A bounce light loop unrolled; cheaper clouds; culling, shadow blur and outline shaders; meshlet shaders.
- Why not: A model of the card's compiler said "faster", the Ally's compiler made them slower. `MSV` broke the picture. The later versions `VCloudFast` and `MeshletVsFast` were never timed.
- Source: private notes `archive/readme-before-2026-10-11.md`, `ally-pass-rank-151234.md`, `backlog-small-wins.md`

<a id="sc"></a>

### Blur shaders cut short

`SC`, `mbtile`, `dofgather`. **Rejected.** The passes never ran in the test.

- Source: commit 27ed504dc

<a id="rippledecal"></a>

### Skip the water ripple pass

`RippleDecal`. **Rejected.** It costs 0.55 ms on the Ally, not the 1.92 first read.

- Why not: The first reading was wrong, and the picture needs the pass.
- Source: private note `ally-ripple-decal.md`

<a id="fsr3_fp16"></a>

### Smaller numbers in the FSR 3 shaders

`FSR3_fp16`. **Rejected.** Not measured.

- Why not: Of no use on the PC: another upscaler runs there.
- Source: private note `windows-gpu-plan.md`

<a id="vtr"></a>

### Virtual shadow map refreshed in time steps

`VTR`. **Rejected.** +0.3 %, noise.

- Source: [fix-audit.md](fix-audit.md) part A

<a id="shadowmode"></a>

### Fewer moving shadows

`ShadowMode`, `ShadowKeep`. **Rejected.** PC 2: +0.4 %. Ally: +2 to 3 % (37.4 to 38.4 fps).

- Side effects: Hid parts of the interface on the Ally.
- Why not: Changes the picture and breaks the interface.
- Source: commits 86c595035 and 4bdd575f3

## Graphics card, lighter picture

These trade picture for speed. World shading is on at a low strength. Everything else is your choice.

<a id="vrsceiling"></a>

### World shading

`VrsCeiling`. **On.** Strength 4: PC +11 to +15 %, PC 2 +3.6 %, Ally +3 to +5 %.

- The game: Every pixel of ground and walls is shaded alone.
- The change: [Variable rate shading](https://learn.microsoft.com/en-us/windows/win32/direct3d12/vrs): a small group of pixels shares one result. Edges stay sharp, because depth is still worked out per pixel. Characters stay at full rate at strength 2. Graphics chips without own memory start at 4, other cards at 2.
- Result: Strength 2, the start value of most PCs, was never measured alone. The first Ally figure (30.7 to 41.0 fps standing) is kept in the chart, but the later, cleaner run says +3 to +5 %.
- Side effects: Surfaces a little softer.
- Source: private notes `perf-ranked-148862.md`, `perf-open-audit-180061.md`; [fps-gpu.md](fps-gpu.md)

![world shading](perf-charts/world-shading.svg)

<a id="vrslight"></a>

### Lighter World shading

`VrsLight`. **On.** PC: 3.35 % less frame time ±0.75.

- The change: Leaves out repeated messages to the driver. Same picture.
- Result: At 1280x720, where the processor was the limit.
- Source: [fps-gpu.md](fps-gpu.md)

<a id="vrsshadowblur"></a>

### Shadow blur for several pixels

`VrsShadowBlur`. **Off.** PC: card -0.12 ms ±0.03 at level 1.

- Source: [fps-gpu.md](fps-gpu.md)

<a id="vrsauto"></a>

### World shading by itself on handhelds

`VrsAuto`. **Removed.** Became the start value.

- Source: commit 33ea0c4d6

<a id="preset"></a>

### Extra Performance presets

`Preset`. **Off.** Performance: PC +3.14 % ±0.08, Ally +3.48 %. Potato: PC +10.5 %, Ally +9.57 %.

- Result: The first PC run of Performance gave +4.3 % ±0.6; the later run on 1.7.61 is the one to use. PC 2: no fps, the processor is the limit there; its card saves 0.52 and 1.82 ms.
- Side effects: Performance: nothing seen in stills. Potato: 20 % of the pixels change.
- Source: private note `extra-performance-settings.md`; [BENCHMARKS.md](BENCHMARKS.md) section (b)

![extra performance pc](perf-charts/extra-performance-pc.svg)

![extra performance ally](perf-charts/extra-performance-ally.svg)

<a id="xgi"></a>

### Bounce light at lower resolution

`XGI`. **Off.** PC +3.6 %, Ally +2.1 %. Card -0.40 and -0.47 ms on game 3.00.02.

- Side effects: Nothing seen in stills. May follow late in motion.
- Source: private note `extra-performance-settings.md`; [fps-gpu.md](fps-gpu.md)

<a id="xfog"></a>

### Coarser fog, or none

`XFOG`, `XFOGS`. **Off.** PC +1.5 to +2.8 %, Ally +0.1 %. XFOGS only in a bundle that lost 3.6 %.

- Side effects: Glow dimmer. Off: 23 % of the pixels change.
- Source: private note `extra-performance-settings.md`

<a id="xao"></a>

### Contact shadows off

`XAO`. **Off.** PC +1.8 %, Ally +2.0 %.

- Side effects: Corners flatter.
- Source: private note `extra-performance-settings.md`

<a id="xpost"></a>

### Motion blur and depth of field off

`XPOST`, `CamEffectsOff`. **Off.** PC +1.8 %, Ally +2.1 %. With bloom +6.7 % ±4.

- The change: Now `CamEffectsOff` in the Camera mod. `XPOST` is the old name.
- Source: private note `extra-performance-settings.md`

<a id="xcld"></a>

### Simpler clouds

`XCLD`. **Off.** PC -0.2 %, Ally +2.5 %.

- Source: private note `extra-performance-settings.md`

<a id="xlod"></a>

### Coarser far meshes

`XLOD`, `FarLod`. **Off.** PC +3.8 % ±2.9 (not proven), Ally -0.4 %.

- The change: `FarLod`, a second way to do it, was never finished.
- Source: private note `extra-performance-settings.md`; commit 28c3f7d0a

<a id="xter"></a>

### Less terrain detail

`XTER`. **Off.** PC: +0.6 %.

- Source: private note `extra-performance-settings.md`

<a id="xshd"></a>

### Sun shadow distance, shadow filter, particles

`XSHD`, `XSHF`, `XPRT`, `ParticleAmount`. **Off.** PC: 0.0, -0.1 and +0.1 %.

- Why off: In a scene without much of either. Particles take 0.30 ms in a boss fight.
- Source: private note `extra-performance-settings.md`; [fps-gpu.md](fps-gpu.md)

<a id="xssr"></a>

### Reflections at half size

`XSSR`. **Off.** PC: card -0.02 ms ±0.02, nothing.

- Source: [fps-gpu.md](fps-gpu.md)

<a id="xres"></a>

### Lower render size

`XRES`. **Off.** At 0.9: PC 109 to 116 fps, PC 2 50 to 53.

- Side effects: Softer picture.
- Source: private note `per-hook-table.md` (#68698)

<a id="renderdistance"></a>

### Objects and grass closer

`RenderDistance`. **Off.** At half: Ally +0.9 and +2.5 %, PC +0.7 and +9.7 %, one launch each.

- Side effects: Things appear closer to you.
- Source: private note `per-hook-table.md` (#67659, #67745)

<a id="particlesize"></a>

### Smaller or fainter particles

`ParticleSize`, `ParticleVisibility`. **Off.** Not measured. Made for a clearer view, not for speed.

- Source: `Nioh3EngineFix.ini`

<a id="xsharp"></a>

### Sharpening

`XSHARP`, `Sharpen`. **Off.** Not measured. No speed-up, it goes with the lower render size.

- Source: `Nioh3EngineFix.ini`

<a id="xhalf"></a>

### Light and clouds every second frame

`XHALF`, `XHALF_Force`, `XHALF_Period`, `XHALF_Run`, `XHALF_Mask`, `HRA`, `HRB`, `HRC`, `HRG`, `HRP`, `HRR`, `HRS`. **Off.** PC 2: 66.5 against 65.0 and 66.0 fps. Ally +6.1 % in a bundle.

- Side effects: The light flickers.
- Why off: Runs only when forced. The first versions (`HRS` and others) never left their branch.
- Source: private note `per-hook-table.md` (#81085)

<a id="xfxlow"></a>

### Effects at lower resolution

`XFXLOW`. **Removed.** 2 to 3 % less card time ±1.5.

- Why gone: Wrong picture: a flame drew over a post in front of it.
- Source: [perf-ideas-pc2.md](perf-ideas-pc2.md) section 5

<a id="rd_characters"></a>

### Distance per kind of object

`RD_Characters`, `RD_Entities`, `RD_Foliage`, `RD_Props`, `ArenaView`. **Rejected.** Not measured.

- Source: settings history of the test branches

<a id="ultraperformance"></a>

### Fixed low resolutions

`UltraPerformance`, `ResolutionPreset`, `NativeTargetFPS`. **Rejected.** Not measured.

- Why not: The game's own resolution setting does the same.
- Source: settings history of the test branches

<a id="foliage"></a>

### Shorter distance for grass and small props (old data edit)

`foliage`. **Rejected.** 113.1 and 113.4 to 115.1 and 114.7 fps, inside launch noise.

- Source: [BENCHMARKS.md](BENCHMARKS.md) section (b)

## Game speed, delay and frame timing

<a id="vrr"></a>

### Real speed below the frame cap

`VRR`. **On.** Game speed 0.83 to 0.90 becomes 1.00. No extra fps.

- The game: Each step moves the game by a fixed 1/30, 1/60 or 1/120 second. When the processor cannot keep up, the game runs in slow motion.
- The change: Each step uses the time that really passed.
- Result: Only when the processor is the limit. When only the graphics card is, the stock game keeps its speed too.
- Side effects: Pauses by itself online.
- Source: [BENCHMARKS.md](BENCHMARKS.md) section (a)

<a id="hitstopfix"></a>

### Slow moments and shots in real time

`HitStopFix`, `RealTick`. **On.** Not a speed-up. Not measured.

- Source: `Nioh3EngineFix.ini`

<a id="aitimer120"></a>

### Enemy timers right at the 120 cap

`AiTimer120`, `GroupTimer120`, `AiStepTime`, `AiApproachReal`. **On.** Not a speed-up.

- The game: At the 120 cap many enemies think every second frame, but some timers count as if it were every frame.
- The change: The timers count real time.
- Source: `Nioh3FramePacing.ini`

<a id="fullrate120"></a>

### Enemies think in every frame at the 120 cap

`FullRate120`, `AiStepReal`, `AiClock120`. **Off.** Not measured.

- Why off: Costs processor time and changes how enemies feel, so it is your choice.
- Source: `Nioh3FramePacing.ini` (#177828)

<a id="tier120floor"></a>

### Fall back to 60 when 120 is out of reach

`Tier120Floor`. **Off.** Not measured.

- Source: `Nioh3EngineFix.ini` (GH #98)

<a id="maxfps"></a>

### Caps above 120

`MaxFps`. **Off.** Not measured.

- The change: 144, 165, 240 or none instead of 120.
- Source: `Nioh3EngineFix.ini`

<a id="maxframelatency"></a>

### How many frames may wait for the card

`MaxFrameLatency`. **Off.** Not measured.

- The change: [2 or 3 waiting frames](https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_3/nf-dxgi1_3-idxgiswapchain2-setmaximumframelatency) instead of 1: maybe more fps, up to one frame more delay per step.
- Source: `Nioh3EngineFix.ini`

<a id="ik"></a>

### Controller read at the start of a step

`IK`. **On.** Estimated 4 to 9 ms fresher.

- Result: On the Ally no effect was seen, because the card is the limit.
- Source: private note `input-latency.md`

<a id="ls"></a>

### Start the step as late as possible

`LS`, `LS_MarginUs`. **Rejected.** Ally: nothing on top of IK.

- Source: commit 6217f9130

<a id="vrrpresent"></a>

### Keep variable refresh working

`VrrPresent`. **Off.** Estimated 7 ms less delay.

- The game: On some starts the game waits for the screen's rhythm. Variable refresh needs [tearing allowed and a sync interval of 0](https://learn.microsoft.com/en-us/windows/win32/direct3ddxgi/variable-refresh-rate-displays).
- The change: Sets both. Windows only.
- Why off: Never measured in the game.
- Source: private notes `vrr-present.md`, `plain-summary-2026-10-09.md`

<a id="framewarp"></a>

### Turns the finished picture to the newest camera

`FrameWarp`. **Off.** Not measured.

- Why off: An experiment. An earlier test of the idea in the presenter fell from 191.9 to 142.2 fps.
- Source: `Nioh3EngineFix.ini`; private note `framewarp-native-192380.md`

<a id="tr"></a>

### One steady timer setting

`TR`. **Off.** No change.

- The game: The controller threads change the [Windows timer resolution](https://learn.microsoft.com/en-us/windows/win32/api/timeapi/nf-timeapi-timebeginperiod) 200 to 500 times per second. Microsoft warns that frequent calls "can significantly affect the system clock, system power usage, and the scheduler".
- The change: Sets it once.
- Why off: Tried twice, dropped twice.
- Source: [fix-audit.md](fix-audit.md) part A

<a id="holdfps"></a>

### Lowers the resolution to hold your fps

`HoldFps`. **Removed.** Not measured.

- Why gone: It sold a lower picture as performance.
- Source: commit db6de9b6d

## Frame generation

The game's FSR frame generation makes its extra frames on the same card, so it costs real frames. On the PC a real frame takes 1.55 ms more of the card (111 to 95 real fps, commit 195c9b25b).

<a id="fg"></a>

### Presenter sleeps

`FG`, `FGOnWine`. **On.** PC: 0.13 of a core on average over 6 launches, one the other way.

- The game: The thread that shows the generated frames watches the clock without a pause.
- The change: A high-resolution timer sleeps for most of that time.
- Result: Ally, together with the Proton side of R1 and L1: 16.4 to 19.3 real fps, because the card got the power the processor no longer burned.
- Source: [BENCHMARKS.md](BENCHMARKS.md) section (a); private note `open-audit-1-109.md` (#169238)

<a id="fgqueue"></a>

### Next real frame starts earlier

`FgQueue`. **On.** Ally: 18 to 27.5 real fps, delay 109 to 68 ms.

- The game: The game starts its next real frame only when the generated one was shown.
- The change: It may start one frame earlier.
- Source: commit 6217f9130 (#165789)

![frame gen queue ally](perf-charts/frame-gen-queue-ally.svg)

<a id="fguiwait"></a>

### Does not wait for the interface twice

`FgUiWait`. **On.** Ally: 22.9 to 23.3 real fps.

- Source: `Nioh3EngineFix.ini` (#172075)

<a id="fgasync"></a>

### Generated frame beside the real one

`FgAsync`. **Off.** Ally: once 27.5 to 29.5 fps, later nothing.

- Why off: The gain did not come back.
- Source: commit 195c9b25b; [fix-audit.md](fix-audit.md) part A

<a id="fgspintrim"></a>

### Shorter exact wait

`FgSpinTrim`. **Off.** About 5 % of wake-ups on the PC came over 1 ms late.

- Source: `Nioh3EngineFix.ini` (#190466)

<a id="fgcpuwait"></a>

### Wait for the interface on the processor

`FgCpuWait`. **Rejected.** 30.6 against 30.7 fps.

- Source: [fix-audit.md](fix-audit.md) part A

<a id="fgpace"></a>

### Own rhythm for generated frames

`FgPace`. **Rejected.** 57.3 to 36.7 fps.

- Source: [fix-audit.md](fix-audit.md) part A

<a id="f1tc"></a>

### Presenter at the highest priority

`F1TC`. **Rejected.** -1.3 %.

- Source: [fix-audit.md](fix-audit.md) part A

<a id="fgcompwait"></a>

### Wait on the compute queue

`FgCompWait`. **Rejected.** Missed its goal.

- Source: [fix-audit.md](fix-audit.md) part A

<a id="fgonecopy"></a>

### One copy less, earlier release

`FgOneCopy`, `FgRelease`. **Rejected.** The Ally test never happened.

- Why not: Unfinished.
- Source: commits 0f24372cb and 35ba12c49; [fix-audit.md](fix-audit.md) part B

## Loading and streaming

Loads wait for the processor more than for the drive. The same load took 10 to 14 s with 7 to 8 cores and 53 to 102 s with about 3.5 (docs/loading-ideas.md).

<a id="ep"></a>

### Events reused for file reads

`EP`. **On for some PCs.** Ally: 96.0 to 47.3 s.

- The game: The game makes and destroys one system event for each of about 640,000 reads. That costs 0.57 microseconds on Windows and 84 under Proton.
- The change: Keeps the events and hands them out again. On under Proton only.
- Result: A second pair of runs gave 98.9 to 50.1 s. Not run again on a current build.
- Source: [BENCHMARKS.md](BENCHMARKS.md) section (c); private notes `pc-vs-ally-load.md`, `loading-ally-fixed.md`

![ally loading](perf-charts/ally-loading.svg)

![proton call cost](perf-charts/proton-call-cost.svg)

<a id="sr"></a>

### Plain reads under Proton

`SR`. **On for some PCs.** Ally: 47.25 to 38.45 s, with EP on.

- The game: A small overlapped read costs about 55 microseconds under Proton, a plain one about 2.
- Source: [BENCHMARKS.md](BENCHMARKS.md) section (c)

![ally loading](perf-charts/ally-loading.svg)

<a id="sh"></a>

### All archives opened for plain reads

`SH`. **Off.** Ally: +10 % in one round, noise.

- Why off: `SR` does it better.
- Source: private note `default-on-candidates-20261023.md`

<a id="rc"></a>

### Read cache

`RC`. **On.** Not measured alone.

- The change: Small reads come from 64 KB blocks in memory.
- Side effects: May read more from the drive: 3.73 against 1.49 GB per load, but on different builds.
- Source: [fix-audit.md](fix-audit.md)

<a id="inflate"></a>

### Faster unpacking

`Inflate`. **On.** 28.6 to 14.2 microseconds per piece, outside the game.

- The game: A load spends 3.5 to 6 s of processor time on unpacking.
- The change: Uses libdeflate. Falls back to the game's code on any error.
- Result: Load times with and without it were not compared.
- Source: `Nioh3Streaming.ini` (#108787); [fix-audit.md](fix-audit.md)

<a id="fileloadprio"></a>

### Loader threads step back

`FileLoadPrio`, `FileLoadPrio_MaxCpus`, `FileLoadPrio_Stream`. **On for some PCs.** 4 cores, with KidstsCap: 72 and 56 freezes become 4 and 5.

- The game: On few cores the loader threads push the frame aside while you walk.
- The change: They run at a lower priority when the game may use at most 8 processors.
- Result: See the chart. PC 2 held to 4 cores / 8 threads, with the streaming threads added: worst freeze 402 to 696 ms before, 124 to 132 after.
- Source: private note `walk-hitch-fix-102935.md` (commit 8e2a5e4d8); `Nioh3FramePacing.ini`

![four core walking](perf-charts/four-core-walking.svg)

<a id="fileloadpoll"></a>

### Loader threads stop spinning

`FileLoadPoll`, `PollFix`, `FileLoadPoll_MaxCpus`, `FileLoadPoll_SpinUs`, `FileLoadPoll_YieldUs`, `FileLoadPoll_SleepUs`. **On.** 4 cores: loader 0.30 to 0.04 cores, Continue 69 to 18 s.

- The change: They pause, give way, then sleep a quarter of a millisecond, and wake when there is work.
- Result: `FileLoadPoll` alone runs only with up to 8 processors, because fps fell on 12. `PollFix` runs everywhere since 1.8.22 and has no own figure.
- Source: private note `per-hook-table.md` (#104047, #103997)

<a id="lw"></a>

### Loaders wake when a step is done

`LW`. **On.** PC loads unchanged: 25.3 and 26.2 against 26.4 and 25.7 s.

- Result: Level 2 on 12 threads cost the 1 % low (54.1 to 46.7 fps), so it runs with 4 or fewer processors only. Level 3 was no better than 2 and never shipped.
- Source: private note `loading-bottleneck.md`; [fix-audit.md](fix-audit.md)

<a id="mlm"></a>

### Four loader loops sleep

`MLM`, `TSQ`, `TSM`, `UTM`. **On.** MLM: that thread took 35 to 84 % of a core.

- The change: Each sleeps 1 ms when a round changed nothing.
- Source: `Nioh3EngineFix.ini`

<a id="lc"></a>

### 16 requests at a time instead of 10

`LC`. **Off.** Slower: 36.7 to 39.6 s against 34.4 to 36.9.

- Source: [fix-audit.md](fix-audit.md) part A

<a id="aq"></a>

### File reads on own threads

`AQ`. **Off.** PC: a loss of 4.9 (the note gives no unit).

- Source: private note `default-on-candidates-20261023.md`

<a id="tsy"></a>

### More streaming workers

`TSY`. **Off.** Not measured. The code says it would not help.

- Source: private note `load-request-re-92324.md`

<a id="pf"></a>

### Reads what the last load read

`PF`, `PFThreads`, `PFLeadMB`, `PFTraces`, `PFMatchPct`. **Off.** Ally: numbers were noise.

- Source: [fix-audit.md](fix-audit.md) part B

<a id="pageload"></a>

### Models and textures load side by side

`PageLoad`. **On.** PC 2: shrine travel 20.7 to 19.2 s.

- The game: Models and textures come in pieces of 64 KB. At most 128 memory batches are open at once, and one single piece is on its way to the card.
- The change: 512 batches and 8 pieces. Same files, same order, same picture.
- Result: PC 2 (RX 6650 XT, 1080p, 3 starts each way, 2027-01-01): shrine travel faster in every pair. First load 32.8 to 30.6 s, not clear. Houses and props that appear late: no gain. Frame rate and picture the same.
- Note: Measured on one PC. The log line `Pages:` shows where pieces wait.
- Source: `mod/streaming/pageload_calc.h`, `Nioh3Streaming.ini`

<a id="nearfirst"></a>

### Near houses and props first

`NearFirst`. **Off.** Not tried in the game.

- The change: Props within 50 m load first, then those within 100 m, then the rest.
- Note: Up to 3.0.3 it put props behind everything else the game loads, more so the longer you played. Leave it off there.
- Source: `Nioh3Streaming.ini`

<a id="propplaces"></a>

### More houses and props at a time

`PropPlaces`. **Off.** PC 2: nothing visible. The wait moves to the files.

- The game: Houses, props and other things share 10 places for loading. All others wait. PC 2 (4 logs, 1405 late props, 2027-01-01): on average 1.5 s in that line, 0.2 s on their own files.
- The change: 11 to 32 places while you play. During loads it stays at 10.
- Measured: PC 2, 3 pairs (24 places, running through Kyoto, 2027-01-01): late props 252, 141, 412 without, 117, 129, 150 with. Waiting for a place 0.9 to 1.7 s, then 0.1 s; for files 0.2 to 0.4 s, then 1.7 to 2.0 s. Lanterns came 0.1 to 0.9 s later in every pair, and one frame took 91 ms.
- Why off: The 64 open files are the next limit. For 40 % of the time the places were full, the 64 open files were used up too, and then more places may not help. 16 places during loads made them slower ([LC](#lc)).
- Source: `mod/streaming/propplaces_calc.h`, `Nioh3Streaming.ini`

<a id="openfilelimit"></a>

### More than 64 open archives

`OpenFileLimit`. **Off.** Not tried in the game.

- Source: `Nioh3Streaming.ini`

<a id="filelinger"></a>

### Keeps archives open

`FileLinger`. **Off.** PC 2: more freezes. Ally: neutral.

- Source: [engineer/performance-features.md](engineer/performance-features.md) (#118013, #118161)

<a id="shortloadend"></a>

### Shorter wait after a load

`ShortLoadEnd`. **Off.** 1.7 to 0.5 s, estimated.

- The game: When all is loaded the game still holds you for 1.7 s.
- The change: Uses the 0.5 s the game has for other cases.
- Why off: New, and it changes what you see. Not online.
- Source: [loading-ideas.md](loading-ideas.md)

<a id="skipstartlogos"></a>

### No logos at the start

`SkipStartLogos`. **Off.** About 10 s per game start.

- Why off: Your choice. No effect on fps.
- Source: [loading-ideas.md](loading-ideas.md)

<a id="shortdeath"></a>

### Shorter defeat screen

`ShortDeath`. **Off.** 2.00 to 0.50 s, three deaths.

- Why off: Your choice.
- Source: [loading-ideas.md](loading-ideas.md)

<a id="autocontinueload"></a>

### Closes the tip page by itself

`AutoContinueLoad`. **Off.** Saves your button press, not loading.

- Source: `Nioh3SkipLoadPrompt.ini`

<a id="lm"></a>

### Gives back memory after a load

`LM`, `LM_Force`, `LM_PeriodMs`, `LM_MinKB`, `LM_BudgetUs`, `LM_SliceMB`. **Off.** Estimated 3 to 6 s on the Ally.

- Why off: Cannot work on Windows and was not measured.
- Source: [fix-audit.md](fix-audit.md) part A; private note `load-memory.md`

<a id="crossworldprewarm"></a>

### Boss in another world prepared early

`CrossWorldPrewarm`, `CrossWorldPreload`, `CrossWorldPreloadAfterSwitch`, `CrossWorldAreaObjSkipMs`, `CrossWorldEarlySwap`, `CrossWorldPlaceableSkip`, `NearArenaOnly`, `CoverReleaseMs`. **On.** PC 2: 27.4 s cold. 1.0 s after 27 s in the menu, at level 2.

- The change: Level 1, the default, loads the boss when you open the menu. Level 2 also loads the world.
- Result: Leaving out far objects or lifting the black screen early gained nothing real.
- Source: private notes `faster-load-pc2-6801.md`, `cross-world-load-2026-10-16.md`

<a id="loadcap"></a>

### Frame limit while loading

`LoadCap`, `LoadCapFps`. **Removed.** Slower: 5.42 to 5.83 and 6.01 s.

- Source: [loading-ideas.md](loading-ideas.md); commit 287aa311d

![load cap loss](perf-charts/load-cap-loss.svg)

<a id="fdhandlecache"></a>

### Remembers open package files

`FdHandleCache`. **Rejected.** Slow opens 79 to 3, freezes still 2.

- Source: [fix-audit.md](fix-audit.md) part A

<a id="streamahead"></a>

### Keeps objects behind you loaded

`StreamAhead`. **Rejected.** Not measured.

- Why not: Uses more memory.
- Source: commit a5ee6eaa8

<a id="loaddefer"></a>

### Texture uploads wait later, idle loader sleeps longer

`LoadDefer`, `RL`. **Rejected.** Not measured.

- Source: settings history of the test branches

## Freezes on first use

The first time a picture needs a new pipeline, the driver has to build it, and the frame waits.

<a id="pj"></a>

### Remembers pipelines between starts

`PJ`, `PJH`, `PJ_KeepOverUpdate`, `PJ_MaxMB`, `PJ_QuietMs`, `PJ_KeepMax`. **On.** PC: 81 to 43 built during play. No freeze to remove there.

- The change: Writes down what the game built and builds it again at the title screen.
- Result: On the PC there were 0 freezes with and without it. PC 2: 2 to 5 without, 9 with it, one test of the first version.
- Side effects: Up to 64 MB on the drive, a few seconds of processor time at the start.
- Source: private notes `stutter-pso.md`, `per-hook-table.md`; [stutter-ideas.md](stutter-ideas.md) section 2

<a id="pl"></a>

### Library for the start-up pipelines

`PL`, `PL_MaxMB`. **On.** No gain in frame time.

- The change: Keeps them in a [pipeline library](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nn-d3d12-id3d12pipelinelibrary).
- Side effects: Up to 1 GB on the drive.
- Source: private note `perf-opportunities-pc-20261015.md`

<a id="wl"></a>

### Closes a forgotten handle

`WL`. **On.** One leaked handle per frame.

- The game: The game asks for the frame wait handle in every frame and never closes it: about 13 million after 60 hours.
- The change: Closes the old one. This is a leak, not an fps fix.
- Source: `Nioh3EngineFix.ini`

## What the mods themselves cost

<a id="addressesahead"></a>

### Finds game addresses before they are needed

`AddressesAhead`. **On.** The first Boss Rush start froze for 159 to 342 ms, 6 of 6.

- The game: On a game version the table does not know, each address was searched when first used: 51 to 55 ms on average.
- The change: One search for all at the start, on a low-priority thread, 527 to 645 ms once.
- Result: The freeze is measured. That it is gone was not checked in the game yet.
- Source: [stutter-ideas.md](stutter-ideas.md) section 1

<a id="skipdebugstring"></a>

### No debug text to Windows

`SkipDebugString`. **On.** Ally: 91 to 0.1 calls per second.

- The game: [`OutputDebugString`](https://learn.microsoft.com/en-us/windows/win32/api/debugapi/nf-debugapi-outputdebugstringa) sends text to a debugger. Under Proton each call is an error that has to be handled.
- Source: private note `backlog-small-wins.md`

<a id="logthread"></a>

### Log lines written by another thread

`LogThread`. **On.** One write once held the game for 0.55 s.

- The change: Most mods hand their lines to a writer thread, and the Core has one of its own. Engine Fix still writes some itself.
- Source: [stutter-ideas.md](stutter-ideas.md) section 3; commit 041bdc73b

<a id="iats"></a>

### No detour through the ASI loader

`IATS`. **On.** PC 2: -1.5 % processor use.

- The game: The ASI loader puts itself between the game and some Windows calls, such as `Sleep`.
- The change: Puts the real Windows functions back.
- Source: `Nioh3EngineFix.ini` (#203269)

<a id="inputhistcache"></a>

### Input display not rebuilt in every frame

`InputHistCache`. **On.** 0.045 of a core with the display on.

- Source: private note `cpu-checklist-193170.md`

<a id="goldkilearn"></a>

### Search for the boss Ki bar

`GoldKiLearn`. **Removed.** 0.30 to 0.35 ms per frame in Training fights.

- Why gone: The search could never find the bar.
- Source: [perf-ideas-pc2.md](perf-ideas-pc2.md) section 4; commit e0a207fdd

<a id="public-2029"></a>

## Differences in the public version 2.0.29

| Key | 2.0.29 | Here |
|---|---|---|
| `Inflate`, `X1`, `DL` | off | on |
| `UiQuadMirror` | off | replaced by `UQ`, on |
| `E1`, `ESM1` | on | off |
| `MeshletCap` | 4 | 0, the game's own number |
| `Barriers` | 2: loaded, not active | 0: not loaded |
| `SkipRenewFilter` | there, without effect | removed |
| `XPOST` | in Engine Fix | `CamEffectsOff` in the Camera mod |

Source: `Nioh3EngineFix.ini` and `Nioh3Streaming.ini` at tag v2.0.29 and here.

<a id="stability"></a>

## Stability guards

They are not in the count, because they do not make the game faster. In normal play they do nothing. All are in `Nioh3EngineFix.ini`.

| Key | State | What it does |
|---|---|---|
| `AiChainGuard` | On | Stops copying a boss's list of next moves at the last readable row |
| `AssertGuard` | On | Writes an internal message to the log and lets the game go on |
| `BannerGuard` | On | Leaves out the text of an area banner when the area is not found |
| `BitFlipGuard` | On | Corrects a wrong address in a sorted list when the right one can be proven |
| `DeviceResetGuard` | On | Holds the picture and tries again when the screen output has to be rebuilt |
| `FGC` | Off | Skips one copy of frame generation when its texture is missing |
| `GadgetListGuard` | On | Reads a missing part of a stage object again, or passes over it |
| `MotionGuard` | On | Treats missing animation data as "no animation" for that frame |
| `OBJN` | On | Skips an empty entry in the object update |
| `PTS` | On | Lets the thread that shows frames wait until its start event exists |
| `PadListGuard` | On | Ends a list of the controller update at an empty link |
| `PadMapLock` | On | One lock for the key map, so that it is not read while it is rebuilt |
| `ResInfoGuard` | On | Skips a resource whose header does not add up |
| `UiNodeGuard` | On | Leaves out a missing piece of a menu for that frame |

`FGC`, as of 25 December 2026: frame generation ran on the ROG Ally X under Linux in the benchmark of 24 October and the `FgQueue` test of November 2026 (game 2.02). We have no recorded test of it under Linux on game 3.00.02.

## What is not in the list

- Measuring tools and the stability guards above. They have switches in the same files: [no-performance.txt](perf-data/no-performance.txt).
- Ideas that nobody built: [perf-ideas.md](perf-ideas.md), [perf-ideas-pc2.md](perf-ideas-pc2.md), [fps-gpu.md](fps-gpu.md), [stutter-ideas.md](stutter-ideas.md) and [loading-ideas.md](loading-ideas.md).

## How we know that none is missing

[`tools/perf-charts/changes.py`](../tools/perf-charts/changes.py) writes this page and compares it with the code. It stops when a key has neither an entry here nor a reason in no-performance.txt. It looks at:

1. every key in the settings files of Engine Fix, Streaming, Frame Pacing, Shader Optimizer and Less Waiting,
2. every key that was ever in the settings file of a performance mod and is gone, on any branch, from the git history ([keys-gone.txt](perf-data/keys-gone.txt)).

A new switch without an entry makes `changes.py --check` fail. By hand we compared the list with the tables in [fix-audit.md](fix-audit.md), [fps-threads.md](fps-threads.md), [perf-ideas.md](perf-ideas.md) and the older version of the [performance guide](NIOH_3_PERFORMANCE.md). That is how changes without a switch got in: shader files and the old scripts. A change that never had a switch and is in none of these pages could still be missing.
