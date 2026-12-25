# Fix audit: every performance fix that is off, limited or never merged, and why

Written 2026-12-24 on try/158. Sources: the shipped settings files, the commits, `docs/BENCHMARKS.md`, `docs/NIOH_3_PERFORMANCE.md`,
`docs/perf-ideas-pc2.md` and the private measurement notes. Nothing was started in the game for this audit.
Since then (try/162): `MeshletCap` is 0 again and `Inflate` is on after its offline proof; the other lines are as of try/158.

Test machines behind the numbers: main PC (Ryzen 5 7600X, RX 9070), PC2 (Ryzen 5 5600X, RX 6650 XT), Ally (Z1 Extreme, Proton).
**Our own benchmarks ran on AMD only: no Intel processor, no NVIDIA or Intel card and no processor with fast and slow cores.** Intel and NVIDIA appear only in [player reports](NIOH_3_PERFORMANCE.md#hardware-from-player-reports).
FPS differ from launch to launch by 5 to 15 % on PC2, so results from separate launches (marked *launches*) do not decide anything small.
Only off / on / on / off inside one launch (marked *ABBA*) counts.

- **A** = good reason, still valid, stays off.
- **B** = the reason was one PC, one old game version, a noisy or missing run, or it was fixed since.
- **C** = no reason was written down.

## Switched on in this branch

`DL`: the collision update no longer runs a search whose result it throws away. It was off because of one run with a bad 1 % low (-54 %), a
number that moves by 80 % between equal runs. Why it holds on every PC:

- **Same result.** The search stores nothing. In the 3.00.02 code (4E625 to 4E68D) every register it sets is written or loaded again before it is
  read, on both ways on (4E6A3 and 4E8DC). On 2.02 180,024 recorded results were equal, also with five threads at once.
- **Less work on any processor.** Old logs show about 80,000 skips per second in play, each one a whole search through scattered memory, for a jump
  and three compares. It needs no special instructions and changes no wait or thread.
- Gain: about 0.01 core (estimate), no visible FPS. Settings files that this mod has
  already moved to the new CPU defaults once (`CpuFixDefaultV = 1`) keep their `DL = 0`; new ones and very old ones get 1.

`X1` (later, 12-24): it was off because "a gamepad plugged in later is not seen". That was not so: the game's own search every 2 s still found it.
But that search is itself the same wait, and with X1 on, the mod menu and the meters asked the empty slots instead. Now a thread of ours looks
for new controllers, the game, the menu and the Input tool take them from it, and in doubt the game asks as before.
In the recordings of 12-23 (main PC, 120 fps) the wait is 3-9 ms (6.3 ms in the middle), once in 1.1 s; the frame next to it took 12 ms instead of
8.3 ms while standing (at worst 18.6 ms) and 11.6 ms instead of 9.9 ms in a fight (at worst 15.2 ms).

## Switched off in this branch

`ESM1` (fog light shafts a little softer, 0.00 ms on PC2) and `E1` (effects that come back into view can lag, at most 0.017 core): they change the
picture and gain nothing. A settings file that says 1 keeps it.

## Looked at and not switched on: `MQ` on Windows

`MQ` is on under Proton only, because no FPS gain was seen on the main PC, in two runs that were both invalid. Checked again offline on 2026-12-24, the
game's own 3.00.02 function against ours: 80 million calls (normal, random and special numbers, denormals on and off), 0 different. The time per
call depends on the caller (Ryzen 5 7600X, best of 300 to 400 rounds, no Intel to try):

| Case | Game | Ours | Ours, reading one float at a time (not merged) |
|---|---|---|---|
| inputs ready, result read afterwards | 10.3 ns | 4.6 ns | 4.9 ns |
| rotation written as four floats just before | 10.1 ns | **12.5 ns** | 5.3 ns |
| as the instance loop at 4321C does it | 14.8 ns | 12.9 ns | 8.2 ns |
| each call uses the last result | 7.3 to 8.5 ns | not tried | **9.3 to 9.6 ns** |
| tiny numbers (denormal) | 7.1 to 7.5 ns | not tried | **14.0 to 14.1 ns** |

Of 309 places that call it, 2 write the rotation as single floats and 12 in two halves right before; for 268 the writer is not visible from there. So it
is usually faster but not in every case, and it stays as it is. The last column would be better for Proton too, if somebody measures it there.

## B: the reason does not hold (any more)

| Fix | Why it is off | What to do |
|---|---|---|
| `MQ` on Windows | only the main PC, both runs invalid | looked at again: stays Proton only, see above |
| `DL` | one noisy 1 % low | **switched on** |
| `SRT` reuse identical descriptor tables | "not tested on 3.00.02"; +1.2 % on PC2, 6 + 6 windows without overlap, 2.02 | start on PC2 (engine-draw) |
| `PGR` closed menus skip the pause check | "not measured", never run | start, live switch exists (engine-updates) |
| `GF` on Windows | "+0.38 %, below the keep bar", both runs invalid | start on PC2 |
| `Inflate` faster unpacking | never compared; same bytes, falls back to the game's code. The work it replaces is 3.5 to 6 s of CPU time per load | start: loads on 4 cores / 8 threads |
| `R2a` barrier packing | gave +4 % once on the Ally, inactive since `Barriers` went to 0 | Ally start |
| `GridFast` | "no gain" on two cards that never reach the tile limit; 0.660 -> 0.382 ms where it works | start on an 8 GB card |
| `TileBatch` | one Ally run at -11.5 % inside a spread of 24.8 % | Ally start |
| `CBF` | -1.25 FPS on PC2 (*ABBA*), from before the card's memory was directly visible there | PC2 start, low priority |
| `SceneBufMirror` | made for PCs without Resizable BAR, never decided there | PC2 start with Resizable BAR off |
| `UiQuadMirror` | copies the whole buffer instead of the used part | rework (engine-updates) |
| `KiBarFastWalk` | reading the uncached buffer costs more than it saves; goes away with the `UiQuadMirror` rework | after the rework |
| `PF` prefetch at loads | Ally numbers were noise | low priority |
| `EP` event pool on Windows | "until the PC A/B is in", which never ran | stays off: at most 0.3 s of one thread per load (estimate), about 0 s of waiting, and it hands events from thread to thread |
| `KL_Div` fixed at 4 | first +1.2 % on PC2, later *ABBA* 45.73 against 45.83 | fixed value stays off; engine-waits builds one that sets itself |
| `MCE` (22e4b3a44, not merged) | same bytes; 1.3 to 3.2 times faster into the card's memory offline, neutral on the Ally | offline proof on 3.00.02, then PC2 start |
| `GCV`, `RPF`, `CbnFuse` (0c74014ff, not merged) | one launch each way, no harm; the freeze of that bundle was `ParamMemo` | engine-draw ports `GCV` |
| `SJW`, `StagePrefetch` (d52f1278c, not merged) | same bundle, never measured alone | engine-updates / engine-waits |
| `RingFullWait`, `CasPause` (d1efaab24, not merged) | same bundle, never measured alone; changes waits between threads | engine-waits decides |
| `ComputePsoSkip` (809bc9bfc, not merged) | same bundle; 559,879 equal dispatches offline | small, after `GCV` |
| `FrameStepEarly` (84bfd5209, not merged) | passed the review, the planned start never happened; changes timing between threads | start on PC2 |
| `FgOneCopy`, `FgRelease` (0f24372cb, 35ba12c49, not merged) | built and reviewed, the Ally run never happened | Ally start with frame generation on |

## C: no reason written down

| Fix | What I found | What to do |
|---|---|---|
| `NS` pause in the empty job search | changes timing between threads, live switch exists | start on PC2 and on 4 cores / 4 threads |
| `NearFirst`, `OpenFileLimit` | new, never in the game | one load each |
| `ShortLoadEnd`, `SkipStartLogos`, `ShortDeath` | shorten the game's own fixed waits: 1.2 s per load, 10 s per start, 1.5 s per death. Off because they change what the player sees | the user's choice, not a speed question |
| `GPF` (ad438d8a0, not merged) | same results on 4000 grids, "off until the PC2 ABBA", none found | engine-hot works on the same code |
| `OctreeGate` (7a88ea392, not merged) | no result found | leave |
| `SkipInlinePool` (2473b0076, not merged) | 28 unneeded threads made and ended per area; no result found | start: walk into new areas |
| `VCloudFast` = 1 (f7829b933, not merged) | bit-exact clouds, no result found | needs a rebuild for the current shader files |
| `MeshletVsFast` (7b8b88c0c, not merged) | "not measured on any device", 0 to 0.2 ms (estimate) | needs a rebuild for the current shader files |
| `OcclMemo`, `SoundOccMemo` (f87b68153, c2086381a, not merged) | equal offline, never installed | engine-hot, small |
| `StreamAhead` (a5ee6eaa8, not merged) | keeps objects behind the camera loaded: more memory | leave |

## A: good reason, stays off

| Fix | Reason |
|---|---|
| `TG` | changes how the game plays |
| `FO` | hangs, +0.4 % |
| `RTP` | +0.1 % |
| `CbvMirror` | PC2 -30 %, main PC -8 to -12 % |
| `CBS` | no gain |
| `GIMerge` | -10.3 % |
| `Barriers` | -7 % |
| `R1`, `R2b` of the barrier set | outside what the D3D12 rules allow |
| `P12` | +0.2 % on PC2, none on the main PC |
| `M1` | an approximation, +0.1 % |
| `M2S` | replaced by `M2` |
| `AS0` | replaced by `AS` |
| `LC` | loads get slower: 36.7 to 39.6 s against 34.4 to 36.9 s |
| `LW = 2` above 4 cores | 1 % low 54.1 -> 46.7 at 12 threads |
| `PoolConsolidate` | froze for players |
| `PFG` | at most 0.008 core |
| `VSMA` | delays texture requests, does nothing on the PCs |
| `LPVR`, `SKYR`, `FOGT`, `CLDR` | change the picture, no gain |
| `MPCS` | needs a changed shader file |
| `DS_AdaptiveWake` | no gain, more CPU |
| `FgSpinTrim`, `CharHelpWait` | no gain |
| `FgAsync` | first Ally run was good, the later one showed no gain |
| `TR` | tried twice, dropped twice |
| `WorkerCap` | for handhelds, by choice |
| `LM` | cannot work on Windows |
| `AQ`, `TSY`, `SH` | no gain; `TSY = 1` is the game's own value |
| `LoadOnlyCpuFixes` | replaced |
| `ParamMemo` (not merged) | 7 freezes in 14 minutes |
| `TSJ` (not merged) | 3 of 3 starts failed |
| `F1TC = 2` (not merged) | -1.3 % |
| `OCI` (not merged) | no gain |
| `MRP` (not merged) | -2.5 % |
| `LW = 3` (not merged) | no gain over 2 |
| `MC`, `MB`, `SN`, `UQS`, `BTF` (not merged) | no gain |
| `PRS` (not merged) | 6.87 against 6.78 cores, no gain |
| `CellPrefetch`, `ChildListPrefetch` (not merged) | at most 0.01 core |
| `FdHandleCache` (not merged) | slow opens fell from 79 to 3, stalls stayed at 2 |
| `HidPollOnChange` (not merged) | about 0.04 core in one pair of runs, and it has to notice every pad change itself |
| `FgCpuWait` (reverted) | flat, 30.6 against 30.7 FPS |
| `FgPace = 2` (not merged) | 57.3 -> 36.7 FPS |
| `FgCompWait` (not merged) | missed its goal, left out when `FgAsync` was ported |
| `VTR` (not merged) | +0.3 %, noise |
| `CacheWaitSkip` (not merged) | the code it skips never runs in play |
| `PreciseWait` (not merged) | the wait it shortens is at most 0.03 ms per frame |

## Fixes that are on: are they universal?

All of them find their place by byte pattern on any game version and stay out when the bytes differ. These are the ones with an open question:

| Fix | Question | What to do |
|---|---|---|
| `MW`, `AW` meshlet and task waits | on for everybody. 4 cores / 4 threads +69 to +82 %. On PC2 (6 / 12) 62.5 -> 56.8 (*launches*), while `MW` alone pooled to -2.5 % = noise and the main PC (6 / 12) had +4 and +11 %. The code explains about 1 % at most (estimate). Same code since 2.02, so the old numbers still apply | `WaitSpinUs` (engine-waits, off by default): a short check before sleeping, only while 2 processors are free, never on 4 cores or fewer, Proton or integrated graphics. Better than a fixed limit by processor count: on 6 / 6 and 8 / 8 it looks at the real load. PC2 ABBA with 50 |
| `WG` wake gate | -5 % on the main PC (*launches*); skips 0.05 % of wakes in steady play, very many in wake storms | keep on; ABBA on 6 or more cores (engine-waits) |
| `AX`, `PD`, `RD`, `LW = 2`, `PrioFix`: on up to 4 physical cores | 4 / 4 gains, 6 / 12 loses, 4 / 8 is flat. **6 cores / 6 threads (i5-9400F class) was never tested**, so the limit of 4 is not proven there | main PC held to 6 processors, one per core |
| `HybridPin` | acts only on Intel processors with fast and slow cores, where nobody measured it; puts loading on the slow cores | needs a player with such a processor |
| `GpuUploadHeap` | the 85 % memory limit is checked when a heap is made, not later; never measured on 8 GB cards with Resizable BAR or on NVIDIA | start on an 8 GB card |
| `RC` read cache | 3.73 GB read per load against 1.49 GB without it, on different builds | one build: `RC = 2`, `RCMaxReadKB = 16`, `RC = 0` |
| `AS` async compute slots | measured on AMD only, refused on Intel cards | needs an NVIDIA player |
| `FileLoadPoll`, `FileLoadPrio` up to 8 logical processors | PC2 held to 4 / 8 has data, 6 / 6 has none | with the 6 / 6 run |
| `DXB`, `SFA`, `SFB`, `LRL`, `OPF`, `P`, `B`, `FPC` | same results, effect never shown alone | harmless, keep |

## Needs one start

Always inside one launch, off / on / on / off, standing and in a fight, frame generation off, no FPS limit.

| Where | Fix | Look for |
|---|---|---|
| PC2 | `WaitSpinUs` 0 / 50, then `WG` | FPS and 1 % low; more than 2 one-ms timeouts per frame in the MW line is bad |
| PC2 | `SRT` | +1 % again; flicker, wrong textures |
| PC2 | `PGR` | menus open and close, the game pauses as always |
| PC2 | `GF`, `NS`, `FrameStepEarly`, `MCE` | FPS; a freeze or a missing frame step ends the test |
| PC2, Resizable BAR off | `SceneBufMirror` | FPS on the i7-6700 kind of PC |
| PC2 held to 4 cores / 8 threads | `Inflate`, `RC` values | load time, CPU time, no missing objects |
| Main PC held to 6 processors, one per core, set before the start | `AX`, `PD`, `RD`, `LW = 2`, `PrioFix`, `FileLoadPoll`, `FileLoadPrio` | FPS and 1 % low at 6 / 6: does the limit of 4 become 6 threads? |
| Ally | `R2a`, `TileBatch`, `FgOneCopy`, `FgRelease` | FPS and watts |
| A player with 8 GB, NVIDIA best | `GridFast`, `GpuUploadHeap` | memory in use, stutter after 30 minutes |
| A player with fast and slow Intel cores | `HybridPin` 0 / 1 | load time, late objects |

`DL` needs no start of its own; the log line "DL: dead first part-map lookup" says ON.
