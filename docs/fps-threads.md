# More fps: the main and render thread

What the game's main thread (`[App]Game`), the replay thread (`SynergisticDispatcherTask`) and the logic tick do and wait for per frame,
what is left to gain there, and what was already tried. Job system and spin waits, and the GPU, are covered by the other two fps branches.

**Read the numbers as marked.** *Measured* = from a profile or log of the game, with the version it was made on. *Estimate* = worked out from
measured parts. *Guess* = no number behind it. Addresses are 3.00.02 unless they say 2.02.

## The gap that matters most

**There is no CPU profile of 3.00.02, and none of a fight on any version.** Every per-function share below is from 2.02. On 3.00.02 there is only
the log: 109-111 fps steady and 91-107 in boss fights at the 120 cap (measured, 23 Dec session), while the logic kept its 119-120 ticks/s and
the main loop had to retry for a late logic packet only 0-4 times/s. So logic was not the limit in that session. Main thread, replay thread or
GPU is, and the log cannot say which. The log lines that could (`BKS`, back-end waits) are off on 3.00.02, because their address is not found.

One 60 s profile in a boss fight decides more than any row below.

## Who limits the frame

| Where | Limit | Kind |
|---|---|---|
| 7600X + RX 9070, 1440p, upscaler, 2.02 | CPU: GPU busy 6.7-6.9 of 10-12.2 ms | measured |
| Same PC, another 2.02 session | GPU: 9.19 of 9.57 ms | measured |
| Players: 97 records from 10 PCs | CPU 43, mixed 5, fps cap 39, GPU 2, unknown 8 | measured |
| Busiest thread in the 48 CPU / mixed records | main thread 37, logic 8 | measured |
| Handheld | GPU / power | measured |

On 2.02 it depended on the scene: with the character standing, the main thread waited about 20 % of its time (about 2 ms a frame) for the logic
thread, while walking it waited for the meshlet requests of the frame before instead (measured, perf-re's notes).

Main thread, share of its busy time (measured, 2.02): recording the draw lists 31-37 % (about 3 us per object), render frame begin 13-19 %,
effects 6-7 %, binding techniques about 6 %. In ms: texture streaming 0.28-0.59, UI 0.35, shadow tiles 0.4, reflection probes 0.27, end-of-frame
flush 0.26.

## Ranked

Gains apply only while the named thread is the limit. "ms" is off a frame of about 9 ms (110 fps), so 0.1 ms is about 1 %.

| # | What | Gain | Kind | Risk | State |
|---|---|---|---|---|---|
| 1 | ~~Skip tiny objects~~ | **none** | **measured in game** | tiny far objects vanish | built, tested, **removed** |
| 2 | `MeshletCap` 4 -> 0 (done) | 0-2 % on the test PC, not proven | one route, 7 starts, 23 Dec | none, the game's own value | default changed |
| 3 | Replay on more than one thread | about 19 % on a PC where replay is the wall | estimate, 2.02 | high, weeks to months | not started |
| 4 | Barrier or wait trims on the replay thread | unknown | no data on 3.00.02 | medium | needs `BKS` or a profile first |
| 5 | Logic joins (`90CA90`, `233BE4`, 2.02) help with work instead of sleeping | up to 0.3 ms per tick | estimate | medium | only when logic is the limit: standing still on 2.02, not in the 3.00.02 session |
| 6 | Keep per-draw constant lookups (`FPC`) across frames | 0.05-0.1 ms | guess | stale data if wrong | not worth it alone |

### 1. Skip tiny objects: tried, no gain, removed

**Measured in the real game:** level 1 (0.3 % of the screen height) -0.41 % +-2.03, level 3 (1 %) +0.33 % +-0.87. Both are noise. Only
230-400 object checks per second were small enough to skip, so 2-4 per frame at about 100 fps, where the estimate needed 100-150. The option
(`[ExtraPerf] SmallObjects`) was never released. Do not build it again. Probably the game's own draw distances already leave little this small (guess).

What stays useful: the object check per view (2.02 `121FC0`, 3.00.02 `14F8ED`) has a size test of its own, a share of the screen at view+`239C`,
read at `14FF71`. Above 0, an object whose width and height both stay below it gets no draw records in that view. It is 0 unless a scene's render graph
sets it (2.02 `84E634`). The last code and its tests are in commit `67ea86489`.

### 2. MeshletCap

Shipped at 4 since 1.9.17; it cuts the pool that answers meshlet requests from 10 threads to 4 on a 7600X. No A/B test of it was found. Timeouts of
the main thread's meshlet wait were 0-0.5 per frame in older logs and 1.3-2.6 per frame on 23 Dec (measured). Version, scene and settings
differ too, so that alone was a suspicion and not a finding.

Tested on 23 Dec (try/114, game 3.00.02, 6 cores / 12 threads, one walking route, one game start per value, about 40 s each):

| Cap | Frame time per start, ms | Frames over 20 ms per start | Over 33 ms |
|---|---|---|---|
| 0 (stock, 10 threads) | 8.972, 8.723 | 10, 2 | 0, 0 |
| 4 | 9.058, 9.043, 9.054 | 11, 7, 17 | 1, 0, 1 |
| 8 | 8.908, 9.001 (9.593 left out: another window was in front) | 3, 2 (10) | 0, 0 (2) |

4 was not better in anything, but the starts of one value differ as much as the values do: no gain is proven. No reason or test for 4 was found in git, notes
or reports; it came in as an untested idea (28b682a85, default 0) and became the default in 5a2f1f4ca the same day. So the default is the game's own number again.
Not tested: 4-core, 8-core and hybrid CPUs, handhelds, and loading.

## How to measure

1. Same save, same spot, camera still, fps cap off or well above what the PC reaches, frame generation off.
2. For an option that applies live: off, on, off, 60 s each. Compare the average frame time, not the fps. Going back to off at the end shows the drift.
3. Do it once at a wide open view (many far objects) and once in a boss fight. Look at the horizon for popping.
4. Below about 0.1 ms the difference is noise.
5. For everything else: a CPU profile of 60 s in a boss fight on 3.00.02.

## Tried and closed, do not redo

| What | Result (measured unless marked) |
|---|---|
| Skipping tiny objects (`SmallObjects`) | -0.41 % +-2.03 and +0.33 % +-0.87: only 230-400 per second are that small |
| Skipping draw state equal to the last draw | nothing to skip |
| Main and render frame overlapping | +0.4 % |
| `RTP`, `PCM` | +0.1 %, +0.5 % |
| `KL_Div` | +1.2 % on the second PC |
| `SRT` (built, off) | +1.2 % on the second PC (53.78 -> 54.44 fps), not tried on 3.00.02 |
| `MB` / `SN` / `MC` | +0.7-1 % |
| Batched barriers, `Barriers = 1` | -7 % |
| `GIMerge` | -10 % |
| `MRP` | -2.5 % |
| `TG` | +2.6-3.3 % on the second PC, closed by decision: it changes behaviour |
| `TSJ` | crashed at start, 3 of 3 |
| Skinning cull | shadows of characters freeze |
| Drawing one list from several threads | the engine has one recording context (from code) |
| Keeping object updates from the last frame | not possible with the engine's data (from code) |
| AI of far enemies | already skipped by the game, all AI together is 0.011-0.017 of a core |
| Hidden effects | at most 0.017 of a core |
| Occlusion culling | the game already has it on in play (from code, not seen live) |

Already shipped: `MW` / `AW` (waits on few-core CPUs: +82 % and +69 % at 4 cores / 4 threads, noisy; nothing at 6 cores), `B`, `PP`, `FPC`, `AABB`, `W6`, `DS` / `DQ`. In the mod but off: `M1`, `E1`.
