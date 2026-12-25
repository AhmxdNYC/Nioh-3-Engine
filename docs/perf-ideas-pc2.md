# Performance ideas from PC2 (2026-12-23)

Eight read-only studies of the game's code, started from the numbers the repo already has. The game was not started and no new
profile was taken.

- Addresses are RVAs, **2.02 / 3.00.02**. A pattern listed here hits exactly once in both game images, unless a row says otherwise.
- **All measured numbers are from game 2.02.** There is no 3.00.02 profile. The user reports the same performance on 3.00.02.
- "Measured" = a number from a log, profile or A/B run, with its source. "Guess" = our estimate, nobody measured it.
- PC = 7600X + RX 9070. PC2 = 5600X + RX 6650 XT on a slow slot. Ally = ROG Ally, Linux.

## Short answer

No single large win is left in the areas we read. The best items are repairs and re-tests of things we already have.

1. `SkipRenewFilter` cleared two wrong fields, so it could not save anything. Repaired, measured at -0.46 % frame time, and removed (docs/fps-gpu.md).
2. `WG` ships on, but its only separate test measured it as a loss. Re-test it.
3. `SRT` is built and measured +1.2 % on PC2, but is still off.
4. `PGR` is on by default: a small cut on the logic thread.
5. Cheaper effects (`XFXLOW`) were built and removed on 23 Dec: wrong picture, see below.

## Ranked list

| # | Idea | State | Measured (2.02) | Guess | How sure | Risk |
|---|---|---|---|---|---|---|
| 1 | `SkipRenewFilter` repair | **removed**: -0.46 % frame time on 3.00.02, 23 Dec | the two passes cost 0.50 of 24.9 ms, Ally fight (#170694): 2.0 % is the ceiling | 1-2 % of GPU time in fights | 90 % that the passes now stop | low: 0 is a value the game ships |
| 2 | `WG` = 0 against 1 | re-test, no build | WG on: -4.9 % fps standing, -5.5 % moving, PC (`6fb03d58d`, separate launches) | 0-4 % fps with WG off | 35 % | none, 0 is the game's own way |
| 3 | `SRT` = 1 | built, off | PC2 53.78 -> 54.44 fps, +1.2 %, 6 + 6 windows without overlap | PC 0.05-0.1 ms on the replay thread, no fps | 80 % that PC2 repeats | low, played only 6 minutes |
| 4 | `GoldKiLearn` = 0 (Training) | **removed** (`e0a207fdd`) | 0.30-0.35 ms of the main thread per frame, only in fights that Training spawned | same | 90 % | none found: it never finds the bar |
| 5 | `XFXLOW` effects at half size | **removed**: wrong picture, 23 Dec | all effects cost 0.89 of 24.9 ms, Ally fight (3.6 %) | 0.2-0.5 ms on the Ally in fights | 45 % | changes the look; effects could vanish in some views |
| 6 | `PGR` pause gate | on by default | gate = 0.5-0.8 % of the logic thread (PC, PC2), 1.35 % Ally | 0.05-0.12 ms per tick on 3.00.02 | 90 % that the gate cost goes, 25 % that fps shows it | low |
| 7 | `TileEvictGate` | not built | walk = 0.88 ms per frame, 1.39 ms with nothing to evict, only over the tile cap (8 GB cards) | 0.6-0.8 ms saved there, 0 on the PC | 65 % for CPU time, 10 % for fps | medium |
| 8 | Token look-ahead prefetch | not built | the cache misses are about 4.6 % of the replay thread's work (PC) | 0.15-0.3 ms on the replay thread | 50 % | low |
| 9 | CBN miss predictor | not built | our own code is about 0.5 ms of PC2's replay thread | 0.1-0.25 ms | 45 % | lost hits cost PC2 fps |
| 10 | Compute table reuse | not built | 0.30 ms is the ceiling, PC2 | 0.1-0.2 ms | 35 % | medium |
| 11 | `ClothSimd` | not built | cloth = 0.11-0.13 of a thread in a boss fight, PC2 | 0.02-0.045 core | 50 % | low, workers only |
| 12 | FSR job setup | not built | the copy inside is about 0.05 ms PC, 0.14 ms Ally | 0.04-0.15 ms, FSR on only | 35 % | low |

Memory gives no fps. Three findings there are listed further down.

## Where, why, and how to measure

Rules for every test on the main PC (game 3.00.02): one launch, order off-on-on-off, 3 rounds, 60 s windows, same save, standing
still, profilers off unless named. CPU items at a 60 fps cap that always holds, judged by CPU ms per frame. GPU items uncapped with
the GPU above 95 %, judged by GPU ms. Keep a row only if all rounds point the same way.

### 1. SkipRenewFilter repair (done: measured -0.46 %, removed, see docs/fps-gpu.md)
- `extraperf.cpp` wrote S+1838h and S+1844h, which are two colour-LUT curve types. The fight filter's fields are
  LensSimulationNoiseStrength S+18B0h and LensSimulationHighPassStrength S+18BCh, the same in both versions.
- Proof: the game's own NOISE_FILTER switch clears S+18B0h (39B468 / 2C96EC). The setters turn a pass on only above 0
  (955DD8 / 558844 noise, 955D98 / 5588B8 high-pass).
- Pattern of the switch: `85 D2 75 08 21 91 B0 18 00 00 EB 18 F3 0F 10 81 B0 18 00 00`.
- Measure: `[ExtraPerf] Preset = 0`, `SkipRenewFilter` 0 / 1, in a boss fight, native resolution, highest graphics, uncapped.
  **Keep:** 0.8 % less GPU time or more. **Drop as a gain:** no change in two different fights.
- Look: no film grain, slightly softer contrast in fights.

### 2. WG re-test
- Site 48C6B / A0A77 in JobWakeOneInPool. Pattern `8B D0 83 E2 FE F0 0F B1 51 10 41 3B C0 75 BC 40 84 C7 74 BF 48 8B 49 08`
  (the call is at +18h).
- Why it may cost: while one woken worker has not started, more wakes in that pool are dropped, so a job group can finish later.
- The old test used separate launches, so it is not proof. No later separate test was found.
- Measure: start with `[Patches] WG = 1`, switch it live. Once at the 60 cap, once uncapped; 1 % low counts as much as the average.
  **Set the default to 0** if off is better by 1 % fps or 5 % in the 1 % low. **Keep 1** otherwise.
- The Ally may still want it on for power. Test it there separately.

### 3. SRT re-test
- Half of the texture tables on the replay thread repeat an earlier table of the same command list. SRT reuses it.
  Calls 118648 / 117DC8 and 118798 / 117F18.
- The note `perf-offkeys-retest-181693` lists it as never measured. That is wrong: `srt-158210/results.txt` has the full run.
- Measure: `[Patches] SRT = 2`, `[Profiler] SrtStats = 1` and `ReplayProf = 1`, live `Tuning.SRT = 0 / 1`. The log must show
  `RPF: layout verified` and `unreadable 0`, otherwise stop.
  **Keep:** reuse 40 % or more and the handlers 0.05 ms per frame lower. **Drop:** reuse under 20 %.

### 4. GoldKiLearn (removed)
- `training_gold_ki.h` walks every UI quad each frame to find the boss Ki bar. Its own comment says it cannot match: the bar's
  width does not follow Ki. The old log has 9 matches, all of the wrong element.
- Measure: Boss Rematch fight, 60 cap, `[Summon] GoldKiLearn` 1 / 0, main thread ms per frame.
  **Turn it off:** 0.2 ms or more saved and the gold Ki look unchanged.
- Not checked: that its hook installs on 3.00.02. Its 2.02 pattern has no hit there.

### 5. XFXLOW (built and removed)
- **Removed, 23 Dec.** In a frozen fight a big flame drew over a post that stands in front of it, and was brighter (main PC, 2560x1440; the pictures
  before and after without it match). The game's half-size buffers do not hold thin things in front of an effect; that happens in the game's own
  shaders, so there is no small repair. Quarter size also tore thin lightning into dashes. Gain: about 2 to 3 % of the card's time, +-1.5.
- The engine can draw effects at half, quarter or eighth size. The table EffectRenderLevelTable0-3 (S+19C4h to S+19D0h) decides.
  Shipped: 0, 1, 1, 1. Level 1: 1, 1, 1, 1. Level 2: 1, 2, 2, 2.
- Readers 11EA0C, 413FDB, 41493C, 414D89 / 121A16, 7000B0, 7003C9, 70060F. Leave the scales at S+19E4h alone: they are divided by.
- Fits the existing `ApplyS` in `extraperf.cpp`, no new hook. Site 39B7CA / 6406FE,
  pattern `FF 90 B8 04 00 00 48 8B 06 0F 28 D6 49 8B 17`.
- Measure: first screenshots with fire, smoke and sparks. Any missing effect = drop. Then a boss fight, uncapped, 0 / 1 / 2.
  **Keep:** 1 % or more in the fight and the user accepts the look. **Drop:** under 0.5 %.

### 6. PGR (built on this branch)
- 324DAC runs every tick for each of 245 menu slots and asks "is the game paused?" first. That question walks all 245 slots again.
  A closed page then does nothing with the answer. 3.00.02 made the walk dearer: one virtual call per filled slot.
- PGR tests "is this page closed" first and skips the question. Site F318B / 324DBB, 7 bytes `80 BA B2 00 00 00 00`.
  Function pattern `48 85 D2 74 ?? 48 89 5C 24 08 57 48 83 EC 20 80 BA B2 00 00 00 00 48 8B DA 48 8B F9 75 ?? E8 ?? ?? ?? ?? 84 C0 75`.
- A page with its own "am I open" function is not skipped. It goes the game's way and is counted.
- Same result, read in 3.00.01 and 3.00.02: all 221 menu classes share one "is it closed" and one gate function, and nothing the gate
  calls writes anything. In the 12-23 profiles the skipped walk is 1.3-1.6 % of the logic thread (43-52 of 3026-4017 samples).
- Tested offline only (`pfcave_test`). Not run in the game.
- On by default; to compare in one launch, live `Tuning.PGR = 0 / 1` (or start with `[Patches] PGR = 2`), field, 60 cap. The answer gives the counts since the last switch.
  1. Counts first. **Drop** if fewer than 50 % are skipped.
  2. Then logic thread CPU ms per tick. **Keep** at 0.03 ms or more in all rounds.
  3. Open and close every menu page, the map, a shrine and photo mode with PGR on. Anything odd = drop.

### 7. TileEvictGate
- Over its texture tile cap, the game walks every streamed tile each frame to find one to throw out, even when none can be due.
  Pass 4A39FC / E66F4, walk 4A2DC8 / E55D0, one grid 12AA5C / 8A678, one texture 12AB0C / 8A728.
- Pass pattern `48 89 5C 24 08 57 48 83 EC 20 80 B9 20 0D 00 00 00 48 8B DA 48 8B F9 74 32 8B 82 60 75 00 00 85 C0 74 08 39 81 F0 08 00 00 77 2B`.
- Idea: remember the earliest frame at which a tile can be due and skip the walk until then.
- Unknown: how many frames the game keeps a tile. A small number kills the gain, so log it first.
- The existing `GridFast` (off) makes the same walk cheaper: median 0.660 -> 0.382 ms. Its fps test was uncapped and does not show that.
- Measure: needs an 8 GB card over the cap. **The main PC cannot answer this.**

### 8. Token look-ahead prefetch
- The replay thread's handlers read an object the moment they get its pointer, and stall. The next pointers are already in memory.
- Largest one: token 44, handler 115A70 / 116A38. It also clears 128 bytes at 115AB3 / 116A7B that it then overwrites in full. That
  dead call could become the prefetch, without touching the handler table that Diagnostics uses.
- Measure: `ReplayProf = 1`, field with many draws, 60 cap. **Keep:** handlers 0.1 ms per frame lower. **Drop** below that.

### 9 to 12, short
| Idea | Where | First step | Keep |
|---|---|---|---|
| CBN miss predictor | our wrapper at 118E19 / 118599 | simulate in `CbvStats`: build only if under 2 % of hits are lost and over 50 % of misses saved | 0.1 ms on the replay thread, PC2 fps not lower |
| Compute table reuse | call 58BEDE / 5D6386, pattern `48 89 45 F0 E8 ?? ?? ?? ?? EB 16 8B 83 C0 05 00 00 3B C7 74 2C` from 4 bytes before | count equal tables: build only at 30 % or more | 0.1 ms on the replay thread |
| ClothSimd | 71130 / 44BBC and 6FA30 / 45310 | speed test on the image bytes: build only at 15 % faster | process CPU ms lower in a boss fight, results equal bit for bit |
| FSR job setup | 3783C24 / 3A96A84, 3788674 / 3A9B4D4, 3786EB4 / 3A99D14 | time the dispatch 37825F4 / 3A95454: stop under 0.1 ms | main thread ms lower with FSR on |

Smaller still: ClearState before Close (490DA3 / 89103), 0.049 ms measured on PC2; only together with another replay change.

## Memory (no fps gain expected)

| Finding | Evidence | Next step |
|---|---|---|
| `GpuUploadHeap` can crowd an 8 GB card with Resizable BAR: its 85 % check runs only when a heap is made, and the 700 MB heap is made at start | read in our code; no measurement on such a card | 4 launches 0 / 1 / 1 / 0 on such a card with `MemStats = 1`. Off for 8 GB if VRAM use passes 90 % or frame times get worse |
| The game's 700 MB upload heap may be too large. Size at 2269698 / 24E9630 | size read in the code; use unknown | log the peak use for 20 minutes. Stop if it is above 550 MB |
| Our RAM sweeper `LM` cannot work on Windows, and misses heaps that hold 170-510 MB after a load | 2.02 dumps, and a small test on PC2 | only if RAM on 16 GB PCs is a goal |

## Already tried: do not repeat

| Idea | Result (all 2.02 or older) | Source |
|---|---|---|
| Barrier batching | -7.1 % (PC) | BENCHMARKS.md |
| `PP` page sweep | +0.13 %, +0.92 %: noise (PC) | BENCHMARKS.md |
| `B` draw-list search | -0.11 % (PC) | BENCHMARKS.md |
| `P12`, physics on 4 threads, `CPU_SPEC_CLASS` | no gain (PC); P12 also none on PC2 | BENCHMARKS.md, `fe044a3ea` |
| `GF`, `MQ` on Windows | **no valid result**, both runs invalid | BENCHMARKS.md |
| CBN + CBT | PC +0.55 % +-0.46, Ally 0, PC2 +15.9 %: shipped | BENCHMARKS.md |
| `CBS`, `CBF` | no measurable change (PC) | BENCHMARKS.md |
| Frame overlap `FO` | native +0.4 % PC2, +0.5 % PC | PERFORMANCE_CHANGES.md |
| `RTP` | +0.1 % (PC2) | PERFORMANCE_CHANGES.md |
| `PCM` | +0.5 % (PC2): shipped | PERFORMANCE_CHANGES.md |
| `TG` | +2.6 to +3.3 % (PC2), but changes game behaviour: stays opt-in | PERFORMANCE_CHANGES.md |
| `KL_Div` | +1.2-1.3 % (PC2), Ally unclear: built, off | PERFORMANCE_CHANGES.md |
| `PL` | no gain | PERFORMANCE_CHANGES.md |
| GHDM shader | +0.37 to +0.65 % (PC), about +0.5 % Ally | BENCHMARKS.md |
| Extra Performance presets | Performance +3.14 % PC, +3.48 % Ally; Potato +10.5 %, +9.57 % | BENCHMARKS.md |
| VSMA, LPVR, CLDR, SKYR, FOGT, ESM1, mpc, mshlod, lodu | neutral | PERFORMANCE_CHANGES.md |
| Sound occluder inline (`OCI`) | no gain | `20efb7e8b`, private notes |
| Job group wait (`JGW`) | count showed nothing to cut | `e6173bac1` |
| `F1TC` = 2 | -1.3 % fps, dropped | `672d1075f`, private notes |
| `FgSpinTrim` | dropped, off | `d44eedffb` |
| `SJW`, StagePrefetch, `SFA`, `SFB` | 6.45 against 6.46 cores: no gain in 2.02. `SJW` is built again for 3.00.x, off: its poll is 0.07-0.09 core in the 12-23 profiles | private notes |
| FarTick | ceiling about 0.01 core | `a13fac744` |
| Meshlet capacity sum (`MC`, `M1`, `M1c`) | no CPU drop, twice | private notes |
| Upload ring prefetch, fence cache, CbnFuse | no cut (#193716) | private notes |
| UI quad mirror (`UQS`) | no gain (#171188) | private notes |
| Occluder memo across frames (`OCM`), retained object update | not the same result as the game | private notes |
| Collision skip, DrawEmit filter, token 0x66 skip, `WorkerCap` for desktops | closed earlier, no number found | private notes |
| `IATS` | -1.5 % CPU on PC2: shipped on | ini, #203269 |

"Private notes" are on PC2 only and are not in the repo.

## Read and found empty

- Longer ExecuteCommandLists ring or larger batches: 0 stalls, 4 of 128 slots used (PC2).
- Larger job batches, including `PFG`: at most 0.008 core.
- Boss fights: not heavier for the CPU than the open field in the one fight we have. Hits, blood and groups of enemies were not in it.
- GPU passes with no result on screen: the game already skips the ones that matter. One open question is the water view.
- The profile lines "8825C", "86DEC" and "mutex pair B611BC" are waits with a wrong label, not work.
- The list walk in 12B440 / 5A7108 was fixed by the developers in 3.00.02. Do not build a patch for it.

## What would help most next

1. One 3.00.02 CPU capture with real stacks (cpuprof), in the field. New and not priced there: 2E6A10 with 74C110, 4C44A4, and the
   pause gate 324F10 + 324FB0.
2. One fight where the player hits back, and one with five or more enemies.
3. The `RPF:` log lines from the main PC on 3.00.02, two minutes in the field and two in a fight.
