# CPU and frame time ideas, ranked by FPS gain (23 Dec 2026)

Area: job system, worker threads, spin waits, total CPU use. The main/render thread and the GPU have their own lists.
**M** = measured, **E** = estimate. Addresses are 3.00.02 unless marked (2.02).
Data on 2.02 is from Oct-Dec 2026; "live 1223" is one real play session on 3.00.02 (Engine Fix 2.0.28).

## What limits FPS

| Situation | Main thread waits for | Source |
|---|---|---|
| CPU-bound, standing still | the logic thread, about 2 ms per frame at 98 fps | M, profile, 2.02 |
| CPU-bound, moving | the meshlet request job of the frame before, about 6 ms per frame inside that wait's function at 104 fps | M, profile, 2.02 |
| GPU-bound | nothing on the CPU helps | M, 28 Oct play session: 79 % of frames |

Test PC (6 cores / 12 threads), 1440p at 50 % render scale, no frame generation: GPU busy 6.7-7.5 ms of 10-12.2 ms frames, so CPU-bound (M, 2.02).
Player reports with performance data (97): CPU 43, frame cap 39, mixed 5, GPU 2, unknown 8 (M).

## Does less spinning give more FPS, or only less heat?

Mostly only less heat and power now.

- The waits that cost FPS are already fixed: MW / AW gave +69-82 % on 4 cores / 4 threads, AW +11 % on 6 / 12 (M, 2.02).
- What still runs on 7-9 cores is real work spread over about 140 threads, not spinning (M, profiles, 2.02).
- Stopping more spins can cost FPS: AX / PD cost about 3 % on 6 or more cores (M, 2.02).
- FPS rises only when the job the main thread is waiting for gets shorter. On handhelds with a shared power limit, less CPU power can also help the GPU (E).

## Ranked ideas

### 1. `MeshletCap`: 4 threads may be too few (tested, default is 0 now)
- **Done on 23 December:** 0 against 4 gave 0 to 2 %, not proven, and the default went back to 0, the game's own 10 threads ([fps-threads.md](fps-threads.md), section 2). The rest of this entry is from before that test.
- What: Engine Fix cut the game's meshlet request pool from 10 threads to 4 on the 12-thread test PC. While you move, the main thread waits for exactly this pool.
- Evidence, 3.00.02, cap 4: 1.61 one-ms waits per frame at 99 fps and 2.05 at 85 fps in play; about 0 in standing scenes at 103-120 fps (M).
  In one session, seconds with 2-3 waits per frame had a median of 87 fps, those with 0.5-1 had 107 (M). The live 1223 session shows a weaker link. This is correlation only: heavy scenes may cause both.
- Expected: unknown. Up to about 1-2 ms per frame while moving if the waits really come from the cap (E).
- Certainty: medium-low. Tried before: no A/B test of the cap was found.
- Risk: low. More threads can take time from other threads on small CPUs.
- Measure: values 0, 4 and 8, one game start each, same walk, at least two rounds in mixed order.

### 2. `M1`: sum the meshlet pool once per call (built here, Off by default)
- What: the request worker (A0BB0) walks the whole page-pool list again for every chunk just to add up its capacity (A0E51). M1 does it once per call and keeps the sum per thread. Before each use it checks that the pool, its mode, the three list heads and the end of each list are unchanged (the game only appends); otherwise it walks again. A second small patch (A0CF1) forgets the sum at the start of each call.
- Evidence: the loop is 43-47 % of the worker function's own samples; that function, with what it calls, is 24.8 % of the moving profile (M, 2.02).
  Test harness on the game's real code: 32 pool nodes about 10-11 us stock, 4 us with M1; 128 nodes 30-34 us, 4 us; 1-8 nodes about equal, sometimes slightly slower (M, not in the game).
- On 3.00.02 (M, saved profile, main PC, Boss Rush fight): the worker function takes 7.7 ms of CPU per frame over all threads, about 90 % of its samples in this loop. That is total CPU work, not frame time.
- Expected: 0.3-1.3 ms of a 10 ms frame while moving and CPU-bound, 0 when standing or GPU-bound (E). Depends on how many pool nodes the game really has, which is not measured.
- Certainty: medium that the job gets shorter, low on the FPS size.
- Risk: low. Results matched stock in all 20,000 random calls on each of 3.00.01 and 3.00.02 (the version before this one also on 2.02). Also with a pool that grows during the call, and with 96 threads at once.
- Tried before: a heap-sum cache for another list (MC) was within noise, +0.70 % with 2.56 % noise, and -0.6 % on a second PC. The old M1 kept its sum across calls and could be stale; it is replaced.
- Measure: M1 off / on / on / off in one game start while moving, CPU-bound, cap off.

### 3. `SRT`: reuse identical descriptor tables (setting exists, Off)
- What: reuses a table already copied in the same command list, on the D3D12 replay thread.
- Evidence: 53.78 to 54.44 fps, +1.2 %, on a 6-core PC, 6 + 6 windows without overlap (M, 2.02).
- Certainty: medium. Risk: low to medium (rendering path). Not tested on 3.00.02.
- Measure: off / on / on / off in one start. It must be started with SRT on or installed.

### 4. `WG`: wake gate (setting exists, On)
- What: skips a second wake while a woken worker of the same pool is still on its way. Made for wake storms after loads on a handheld.
- Evidence: now skips a median of 1 wake per second and lets 4003-5356 through, 0.05 % (M, 3.00.02). In November WG = 1 measured -4.9 % standing and -5.5 % moving, in separate game starts (M, 2.02); a later test of a bundle that included it was noise.
- Expected: about 0 either way (E). Measure once, then leave it alone.

### 5. Shorter logic frame when standing still (no design yet)
- The main thread waits about 2 ms per frame for logic there (M, 2.02). On 3.00.02 logic kept its 120 ticks per second in a capped session (M), so this may no longer be the limit.
- Next step is a profile on 3.00.02, not a patch.

## Closed, do not try again without new data

| Idea | Result |
|---|---|
| MRP | -2.5 %, dropped (M) |
| Barriers 1 | -7 % (M) |
| Paired readback | at most 3.2 % (E), not built |
| KL_Div | +1.2 % on one PC only (M) |
| Draw-emit last-value filter, effect record skip | nothing to gain |
| Retained object update | not feasible |
| TG, SN, MB, RTP, PL, CBF, GridFast, DVF, CHW, TSJ, GIMerge, ESM1, occluder cuts, AI / effects skip, MPY, FO, AS0 | tested or ruled out earlier |

## Needs the real game, in this order
1. ~~`MeshletCap` 0 / 4 / 8~~ (done).
2. `M1` off / on while moving.
3. `SRT`, then `WG`.

None of the expected gains above is proven on 3.00.02 yet.
