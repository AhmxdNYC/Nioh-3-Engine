# Getting the best performance out of Nioh 3

## TL;DR

**What is wrong**

- The game wastes the processor. Many threads ask "is it done yet?" over and over instead of sleeping.
- One thread sends all commands to the graphics card, and the rest waits for it. More cores do not help with that.
- When the processor is too slow, the game goes into slow motion.
- "FPS dynamic adjustment" can cost a lot of fps. Turn it off.
- Global illumination at Highest is very expensive. Use High.
- Loading waits for the processor, not the drive, and then for fixed timers on top.

**What we rewrote**

- **Threads:** waits that sleep, wake-ups only when there is work, thread pools sized for your cores.
- **Graphics card:** data is sent only when it changed, cheaper pipeline lookups, World shading, faster shaders.
- **Frame generation:** the next real frame starts earlier, no double wait for the interface, a presenter that sleeps.
- **Game speed and input:** each step uses real time, the controller is read later and so fresher, no search for controllers in the game thread.
- **Animation and world:** cloth, bones and body boxes are calculated several numbers at a time, object updates do less.
- **Loading and streaming:** faster unpacking, cheaper file reads on Linux, loader threads that step back, boss worlds prepared ahead.
- **Stability:** extra stability guards.

**Is it the open world?** Not only. Boss fights run at about the same fps on our PC. The open world adds freezes while you move, mostly on processors with few cores. Nobody has made a matched test.

**Is it Nioh 3 or the Katana engine?** Both. The costly waits and the single command thread are engine code. The bad settings and the fixed load timers are Nioh 3's own. We have measured no other Katana game.

**On which hardware?** We benchmarked an AMD desktop, a second AMD desktop with a slow link to its card, and the ROG Ally X on Linux. Players also sent reports from Intel and NVIDIA PCs, see [the list](#hardware-from-player-reports).

**What we could not fix:** the Ally is far from a smooth frame rate at maximum settings, and the single command thread is still single. On a good PC our fixes mostly save processor time and add few frames.

Every change with its result: [PERFORMANCE_CHANGES.md](PERFORMANCE_CHANGES.md).

## What you can do in the game's settings

| Setting | Do this | Why |
|---|---|---|
| FPS dynamic adjustment | Off | 74.7 fps on, 107.8 and 109.1 off (PC, stock game) |
| Global illumination | High, not Highest | 2.5 ms against 0.71 ms per frame on the PC, 11 to 14 ms more on the Ally |
| VSync, with a FreeSync or G-Sync screen | Off | About 16 ms less delay at a 60 fps cap (PC, FreeSync) |

![FPS with the game's dynamic adjustment on and off](perf-charts/dynamic-fps-setting.svg)

## How to read the numbers

Every number comes from a note or benchmark file named next to it. "Private note" means that it is not published. Some published notes are in [`research/`](../research/).

| Name | Machine |
|---|---|
| PC | Ryzen 5 7600X, RX 9070, Windows 11, 1440p |
| PC 2 | Ryzen 5 5600X, RX 6650 XT, Windows, 1080p. Its card sits behind a slow link of about 0.8 GB/s, so it is a worst case and not a typical mid-range PC |
| Ally | ROG Ally X, Z1 Extreme, Linux (Bazzite) with Proton, 25 W for processor and graphics together |

Our own benchmarks ran on these three machines only, and all three are AMD. Intel processors and NVIDIA cards appear only in player reports, which nobody controlled ([list](#hardware-from-player-reports)). No report with an Intel graphics card has come in. Most measurements are from game version 2.02; what comes from 3.00.02 says so.

## What limits which machine

| Machine | The limit | What follows |
|---|---|---|
| PC, high settings or frame generation | The graphics card, 90 to 92 % busy | Processor fixes give no fps |
| PC, lower settings | The processor. The card was busy 6.7 to 6.9 ms of frames of 10 to 12 ms | Processor fixes count |
| PC 2 | The thread that sends commands, 78 % busy. The main thread waits about 6.1 ms per frame for it | Only less work for that thread helps |
| Ally | Graphics and power: 87 to 98 % busy at the 25 W limit | Saved processor power goes to the graphics chip |
| Player reports, 200 records from 14 PCs | Processor 85, frame cap 76, mixed 8, graphics card 4, unknown 27 | Mostly the processor or the frame cap, hardly ever the card |

Sources: [fps-threads.md](fps-threads.md); private notes `session-2026-10-08-perf.md`, `cpu-bound-midrange.md`, `ally-report-2026-10-06.md`.

### Hardware from player reports

These are not benchmarks. Players chose the scene, the settings and the mod version, and only people who send reports are in the list. "What limited it" is what the mod's own meter wrote into the report.

| Processor | Cores / threads | Graphics card | System | Reports | What limited it |
|---|---|---|---|---|---|
| Ryzen 5 5600 | 6 / 12 | RTX 4060 | Windows | 52 | Processor 43, frame cap 5, unknown 4 |
| Core Ultra 7 265F | 20 / 20 | RTX 5060 Ti | Windows | 50 | Processor 25, frame cap 15, mixed 1, unknown 1 |
| Core i7-6700 | 4 / 8 | RTX 3050 | Linux 24, the rest Windows or not recorded | 45 | Frame cap 22, mixed 7, processor 6, graphics card 4, unknown 6 |
| Ryzen 9 7845HX, laptop | 12 / 24 | RTX 4080 Laptop | Windows | 13 | Frame cap 10, processor 2, unknown 1 |
| Ryzen 7 5800X | 8 / 16 | RTX 4070 SUPER | Windows | 13 | Frame cap 11 |
| Ryzen 5 9500F | 6 / 12 | RTX 5060 Ti | Not recorded | 9 | Processor 1, frame cap 1, unknown 6 |
| Ryzen 5 7600X | 6 / 12 | RTX 5070 | Windows | 8 | Frame cap 8 |
| Ryzen 7 7800X3D | 8 / 16 | RTX 4070 SUPER | Not recorded | 8 | Frame cap 1, unknown 7 |
| Core i9-14900HX, laptop | 24 / 32 | RTX 5070 Ti Laptop | Windows | 6 | Processor 3, frame cap 2, unknown 1 |
| Core i9-10850K | 10 / 20 | RTX 3080 | Windows | 3 | Processor 3 |
| Ryzen 7 9800X3D | 8 / 16 | RTX 5070 Ti | Windows | 1 | Frame cap 1 |
| Core i7-10700K | 8 / 16 | RTX 3090 | Not recorded | 1 | Processor 1 |
| Core i5-9400F | 6 / 6 | RX 6600 | Not recorded | 1 | Processor 1 |
| Ryzen 7 7700 | 8 / 16 | Not recorded | Not recorded | 1 | Unknown 1 |

Counted on 25 December 2026 from the reports of November and December 2026. Equal hardware counts as one PC. A report sent twice counts once, and reports without a processor name are left out. Our own three machines are left out too. Not every report has a performance line, so the last column can add up to less. Source: the project's report tracker, read with the parser from the private note `mainthread-weakcpu-182147.md`, whose older count was 97 records from 10 PCs.

## Is it the open world?

**No, not only.** The basic cost of a frame is there in boss arenas too. The open world adds two things: stutter while you move, and views with a lot in them.

![Open world and boss fights in four play sessions on the PC](perf-charts/open-world-or-boss.svg)

| Question | Answer | How we know |
|---|---|---|
| Is the open world slower on average? | Hardly, on our PC. In four sessions the two were within 1 to 2 % twice, and the open world was 4 to 11 % behind twice | Measured, 2.02, not matched |
| Does it need more of the processor? | A little to clearly more: 79 % against 74 and 76 % in one session | Measured, 2.02, not matched |
| Can a boss arena be the slower place? | Yes. With frame generation one arena ran at 130 shown fps, exploring the mission before it at 168. On 3.00.02 the log says 91 to 107 fps in boss fights and 109 to 111 otherwise, with a 120 cap | Measured on the PC, one session each |
| Does moving through the world cause stutter? | Yes, with 4 cores / 4 threads: 259 freezes of 100 ms or more, 27 with our fix. With all 12 threads of the same PC there was nothing to fix | Measured, 2.02 |
| Do dense places cost the graphics card more? | Yes. On PC 2 one step, sorting out what is visible, took 6.49 ms in dense places and 0.58 ms in light ones | Measured standing still, 2.02 |
| What do players say? | A player with 4 cores / 8 threads: 30 to 45 fps in the open world, 20 to 30 after a teleport. Others on forums name the open world as the place where 60 fps does not hold | Player reports, no test |

**Why it stutters there:** while you move, the game loads the next part of the world. On few cores the loading threads push the frame aside. In 45 minutes of that player's log, loading was named at 49 freezes, 15 seconds in all.

**What nobody has measured:** the same PC, settings and version in the open world and in an arena, one after the other on a fixed route. There is also no recording of the graphics card while moving through the world. So "about the same" is what we saw in normal play, not a proof.

Sources: private notes `manual-cpu-gpu-2026-10-13.md`, `session-2026-10-08-perf.md`, `weakcpu-148792.md`, `gpu-pass-rank-181551.md`, `research.md`; [fps-threads.md](fps-threads.md).

## Is it Nioh 3 or the Katana engine?

**Both, and the costly waits are mostly in the engine part.** The threads that wait by asking and the single command thread sit in code we read as engine code. The bad settings, the timers on top of loads and the amount of world are Nioh 3's own. Whether other games on the engine suffer the same way we do not know: **we have measured no other Katana game.**

[Wikipedia lists](https://en.wikipedia.org/wiki/Katana_Engine) Nioh 3, Rise of the Ronin, Wo Long and Dynasty Warriors: Origins as Katana Engine games. The engine was called KTGL before, and that name is still in Nioh 3's program file. Engine and game are one file without a marked border, so "where it sits" is our reading of the code.

| What is bad | Where it sits | How we know | Other Katana games |
|---|---|---|---|
| Threads that wait by asking | Engine: its job system and its waits for the graphics card | Code read, cost measured | Not checked |
| One thread sends all commands | Engine: KTGL records the commands, one thread replays them | Code read, cost measured | Not checked |
| Fixed step, slow motion | The main loop. Engine or game is not clear from the code | Code read, slow motion measured | Player reports only, see below |
| Asking empty controller slots | The input thread. Engine or game is not clear from the code | Code read, spikes measured | Not checked |
| FPS dynamic adjustment | Nioh 3: a setting, and it only switches between 30, 60 and 120 | Code read, cost measured | Not checked |
| Global illumination at Highest | Nioh 3: a setting | Cost measured | Not checked |
| Fixed waits at loads, logos and defeats | Nioh 3: its own load and start sequences | Code read, times from logs | Not checked |
| How much world and how many characters each frame updates | Nioh 3: its content | Cost measured, nothing to compare it with | Not checked |

**The fixed step is not a law of the engine, if players are right.** In a [ResetEra thread](https://www.resetera.com/threads/nioh-3-pc-performance-thread.1419121/page-7) one player calls Dynasty Warriors: Origins the first Katana game in a long time whose game logic is not tied to the frame rate. Others there name Stranger of Paradise and Atelier Yumia as games that have the problem. For Rise of the Ronin, players report [slow motion and high processor use](https://www.resetera.com/threads/rise-of-the-ronin-pc-performance-thread.1130673/page-4). These are reports, not tests, and we found no test that confirms them.

Sources: [job system](../research/job-system.md), [command stream](subsystems/gfx-submission.md), [frame timing](../research/frame-timing.md), [input thread](../research/input-thread.md), [symbols](../symbols/symbols.tsv).

## What is bad in the game

### 1. Threads that wait by asking

Many waits in the game are loops around `Sleep(0)`: ask, give up the turn, ask again. Microsoft says that [`Sleep(0)`](https://learn.microsoft.com/en-us/windows/win32/api/synchapi/nf-synchapi-sleep) returns at once when no other thread is ready, so the core stays busy with waiting. Windows has a call made for this, [`WaitOnAddress`](https://learn.microsoft.com/en-us/windows/win32/api/synchapi/nf-synchapi-waitonaddress), which wakes the thread when the value changes.

- About 140 worker threads wake up to 10,000 times per second (private note `ally-report-2026-10-06.md`).
- On the PC the game used 8.6 to 9.4 of 12 logical processors, much of it for nothing (private note `session-2026-10-08-perf.md`).
- On 4 cores the waiting threads take the time from the thread they wait for. That is why the same fix gives +82 % fps on 4 cores / 4 threads and nothing on 6 cores / 12 threads ([MW](PERFORMANCE_CHANGES.md#mw)).

**What we do:** the big waits really sleep. This is the largest group of changes that are on.

### 2. One thread sends everything to the graphics card

The main thread prepares the frame, a second one turns it into Direct3D 12 commands. If the second is behind, the first waits. On PC 2 that wait is about 6.1 ms of each frame, so making the main thread faster gave +0.1 % there (private note `cpu-bound-midrange.md`).

**What we do:** less work for that thread. The best result is on PC 2, +15.9 % by not sending constants again that did not change ([CBN](PERFORMANCE_CHANGES.md#cbn)). On the other two machines the same change gives nothing.

**Not fixed:** sending from several threads. We estimate about 19 % where this thread is the limit, for weeks to months of work ([fps-threads.md](fps-threads.md)). Nobody has started it.

### 3. Slow motion when the processor is too slow

Each step moves the game by a fixed 1/30, 1/60 or 1/120 second. When the processor manages fewer steps than the cap asks for, time in the game runs slower: 0.83 to 0.90 of the real speed ([BENCHMARKS.md](BENCHMARKS.md), section a). If only the graphics card is slow, the game keeps its speed.

**What we do:** each step uses the time that really passed ([VRR](PERFORMANCE_CHANGES.md#vrr)). It is not more fps, but the right speed.

### 4. Graphics: no single big mistake, one bad setting

![Where the graphics card spends a boss fight](perf-charts/gpu-passes-fight.svg)

We looked for one expensive mistake in the picture and did not find one. In a fight on 3.00.02 the largest group is bounce light and reflections with 0.78 ms of a frame of 9 to 10 ms ([fps-gpu.md](fps-gpu.md)). Rewritten shaders that keep the picture the same gave half a percent at best, and some were slower on the Ally.

The exception is global illumination at Highest, see the settings above (private note `gpu-maxsettings.md`).

**What we do:** World shading takes fewer samples on the ground and walls ([numbers](PERFORMANCE_CHANGES.md#vrsceiling)). The Extra Performance presets, off by default, trade picture for speed: +3.1 % without a difference we could see in stills, +10.5 % with a clear one (PC, [details](PERFORMANCE_CHANGES.md#preset)).

### 5. Loading

A load of a world has three parts ([loading-ideas.md](loading-ideas.md)):

1. **Unpacking and creating objects.** Limited by the processor: 10 to 14 seconds with 7 to 8 cores for the game, 53 to 102 seconds when it got only about 3.5.
2. **A fixed wait of about 1.7 seconds** after everything is done.
3. **More fixed waits elsewhere:** about 10 seconds of logos at the start, 2 seconds after a defeat.

An older version of this page said that 60 % of a load is waiting after the loader is done. Later logs corrected that: it is the 1.7 seconds. The rest was probably the tip page waiting for a button.

**What we do:** the big gains are under Linux, see below. The fixed waits can be shortened, off by default because it changes what you see. A frame limit during loads made them slower and [was removed](PERFORMANCE_CHANGES.md#loadcap).

### 6. Freezes and spikes

| Cause | Size | State |
|---|---|---|
| Too few cores while walking: loading threads push the frame aside | On 4 cores 56 and 72 freezes of 250 ms or more in 5 minutes | 4 and 5 with two changes, see the chart |
| Looking for controllers in empty slots | 3 to 9 ms, about once per second (3.00.02) | [Moved to another thread](PERFORMANCE_CHANGES.md#x1), no recording with the fix yet. Microsoft advises [not to do this every frame](https://learn.microsoft.com/en-us/windows/win32/xinput/getting-started-with-xinput) |
| Shader pipelines built at first use | October, 2.02: worst 153 ms, boss kills 98 to 167 ms | December, 3.00.02: no source of freezes on the PC any more |
| Our own mods looking up addresses | 159 to 342 ms at the first Boss Rush start | Fixed in the code, not yet checked in the game |

![Freezes and fps while walking on 4 cores](perf-charts/four-core-walking.svg)

On 3.00.02 fights on the PC are mostly clean: the worst frame in 30 seconds is usually 12 to 25 ms. The long freezes of the old game version were never fully explained ([stutter-ideas.md](stutter-ideas.md)).

### 7. The screen

On some starts the game waits for the screen's rhythm although variable refresh is on. That costs about 7 ms, and 8 to 20 % of the frames are never shown (private note `vrr-present.md`). Our fix for it is off because nobody measured it in the game.

## What we changed in the engine

The mod replaces parts of the engine while the game runs. The game's own program file on the drive is not changed. We tried 215 changes: 83 are on, 75 are in the mod but off, 9 were removed and 48 rejected ([full list](PERFORMANCE_CHANGES.md)). These are the big parts:

| Part | What is different now | What it gives |
|---|---|---|
| Waiting | The big waits sleep instead of asking ([MW](PERFORMANCE_CHANGES.md#mw), [AW](PERFORMANCE_CHANGES.md#aw), [main loop](PERFORMANCE_CHANGES.md#ds), [present](PERFORMANCE_CHANGES.md#w6)) | +82 % and +69 % fps on 4 cores / 4 threads. Little or nothing on 6 cores / 12 threads |
| Waking up workers | One wake-up at a time, none without work, pools sized for the cores ([WG](PERFORMANCE_CHANGES.md#wg), [WK](PERFORMANCE_CHANGES.md#wk), [KidstsCap](PERFORMANCE_CHANGES.md#kidstscap)) | 4.9 to 5.5 % less processor time on the PC for WG. WK alone does almost nothing |
| Constants | Compared first, sent only when they changed ([CBN](PERFORMANCE_CHANGES.md#cbn)) | PC 2 +15.9 % fps, the other two machines nothing |
| Frame generation | The next real frame starts earlier, no second wait for the interface, the presenter sleeps | See [Frame generation](#frame-generation) |
| Game step | Moves the game by the time that really passed ([VRR](PERFORMANCE_CHANGES.md#vrr)) | Real speed instead of 0.83 to 0.90. No extra fps |
| Controller | Read at the start of the step ([IK](PERFORMANCE_CHANGES.md#ik)). The search for new controllers runs on a thread of the mod ([X1](PERFORMANCE_CHANGES.md#x1)) | Estimated 4 to 9 ms fresher, and a 3 to 9 ms wait about once per second less. Neither checked in a recording |
| Unpacking | A faster library, libdeflate ([Inflate](PERFORMANCE_CHANGES.md#inflate)) | 28.6 to 14.2 microseconds per piece outside the game. Load times not compared |
| File reads on Linux | Events are reused, reads are plain ([EP](PERFORMANCE_CHANGES.md#ep), [SR](PERFORMANCE_CHANGES.md#sr)) | Ally loads 96.0 to 47.3 s, and 47.25 to 38.45 s in another test |
| Loader threads | They step back for the frame and stop spinning ([FileLoadPrio](PERFORMANCE_CHANGES.md#fileloadprio), [FileLoadPoll](PERFORMANCE_CHANGES.md#fileloadpoll)) | 4 cores: 72 and 56 freezes became 4 and 5. The Continue load went from 69 to 18 s |
| Boss worlds | A boss in another world is loaded while you are still in the menu ([CrossWorldPrewarm](PERFORMANCE_CHANGES.md#crossworldprewarm)) | PC 2: 27.4 s cold, 1.0 s when the whole world was prepared for 27 s. The default prepares only the boss |
| Cloth, bones, body boxes | Four numbers at a time ([CLS](PERFORMANCE_CHANGES.md#cls), [MQ](PERFORMANCE_CHANGES.md#mq), [AABB](PERFORMANCE_CHANGES.md#aabb)) | Cloth up to twice as fast or more outside the game. No fps gain seen in the game. MQ is on under Proton only |
| World shading | New: fewer samples on ground and walls ([numbers](PERFORMANCE_CHANGES.md#vrsceiling)) | At strength 4: PC +11 to +15 %, PC 2 +3.6 %, Ally +3 to +5 %. The picture gets slightly softer |
| Shaders | Culling and shadow depth rewritten, same picture ([mpc27](PERFORMANCE_CHANGES.md#mpc27), [GHDM](PERFORMANCE_CHANGES.md#ghdm)) | Culling 0.71 to 0.33 ms on the Ally. Shadow depth about half a percent of fps |
| Stability | Extra stability guards ([list](PERFORMANCE_CHANGES.md#stability)) | No speed |

**Delay with everything on.** On PC 2 the time from the start of a frame to the screen fell from 79 to 41 ms (median), at the same 37 fps. That is stock against mod 1.7.44 on 9 October 2026, game 2.02, with the graphics card as the limit. It is PresentMon's [display latency](https://github.com/GameTechDev/PresentMon/blob/main/README-ConsoleApplication.md), not the time from a button press. It was compared once, and we do not know which change did it. The stock game had more frames waiting (private notes `plain-summary-2026-10-09.md`, `gpu-scheduling-sync.md`).

## Frame generation

The game starts its next real frame only when the generated one was shown. That costs real frames and adds delay. We rewrote three parts of it:

- **The next real frame starts earlier** ([FgQueue](PERFORMANCE_CHANGES.md#fgqueue)). ROG Ally X, Linux, boss fight, FSR: 18 to 27.5 real fps, and the delay from input to screen went from 109 to 68 ms, 38 % less.
- **No second wait for the interface** ([FgUiWait](PERFORMANCE_CHANGES.md#fguiwait)). ROG Ally X: 22.9 to 23.3 real fps.
- **The presenter sleeps** until the generated frame is due ([FG](PERFORMANCE_CHANGES.md#fg)). ROG Ally X, together with two other sleeping waits: 16.4 to 19.3 real fps. PC: about 0.13 of a core less.

![Frame generation on the ROG Ally with and without FgQueue](perf-charts/frame-gen-queue-ally.svg)

These are separate tests on game 2.02, so the gains do not add up. The number of runs for FgQueue was not written down. FSR frame generation itself is not free: 1.55 ms of the card per real frame, 111 to 95 real fps on the PC (commit `195c9b25b`).

## Windows and Linux

![The cost of one event and one small read on Windows and under Proton](perf-charts/proton-call-cost.svg)

- **Small system calls cost far more under Proton.** The game makes one event for each of about 640,000 reads during a load. Reusing the events halved the load on the Ally, from 96.0 to 47.3 seconds. Plain reads took another test from 47.25 to 38.45 seconds. Those are two tests on two builds, not one chain, and nobody repeated them on a current version ([BENCHMARKS.md](BENCHMARKS.md), section c). Both are on under Proton only.
- **A shader can be faster on one and slower on the other.** Our rewritten fog lost 0.33 to 0.54 ms on the Ally (private note `gpu-fog-rewrite.md`).

## Do the fixes help? The honest table

One benchmark compares the bare game with everything together: the Yoritomo fight on 24 October 2026, game 2.02, two chunks per value ([report](final-bench/report.md)). "Fixes" keeps the picture. "Fixes + lighter picture" does not.

| Machine | Frame gen | Stock | Fixes | Fixes + lighter picture |
|---|---|---|---|---|
| PC | off | 75.84 | 98.46 | 98.78 |
| PC | on | 141.42 | 144.41 | 151.58 |
| PC 2 | off | 41.72 | 46.87 | 47.32 |
| PC 2 | on | 77.07 | **73.59** | **74.30** |
| Ally | off | 34.63 | **32.58** | 39.02 |
| Ally | on, shown fps | 42.06 | 44.65 | 52.38 |

Bold is slower than stock.

![Final benchmark, average fps](perf-charts/final-bench-average.svg)

![Final benchmark, 1 percent low](perf-charts/final-bench-low.svg)

- **Do not count on the PC's jump from 76 to 98.** It never came back. Switched live in one start, the same fixes gave 0 to +2.5 %.
- **PC 2 with frame generation got slower.**
- **The Ally's values scatter widely**: two chunks with the same settings gave 33.06 and 44.97. Its 1 % low got worse, 29.79 to 26.44 and 24.39. "Stock" there is the mod with every fix off.
- The current version was never compared with the bare game like this.

## What we could not fix

- **The Ally's power.** 60 fps at maximum settings is 3.5 to 4.5 times away. Everything that keeps the picture is worth about 5 to 12 ms together, by estimate (private notes `gpu-maxsettings.md`, `gpu-savings-round2.md`).
- **The single command thread** (point 2).
- **Processor use that fills the PC.** Without a frame cap the game takes what it can get, so saved time turns into more frames and not into a cooler PC. A frame cap does make it cooler (private note `cpu-4core-breakdown-189822.md`).
- **Effects one frame late** would let two frames overlap. The version that keeps the game's result gave +0.4 to +0.5 %, and a test build hung ([overlap](PERFORMANCE_CHANGES.md#frameoverlap)).

## Limits of these numbers

- Values from different days, scenes and settings do not add up. Equal runs in separate starts differ by about 5 % on the PC and by 5 to 15 % on PC 2.
- Linux means one Ally, few runs and a wide scatter.
- Some of our own older figures were wrong and are withdrawn, for example +7 to +12 % for [W6](PERFORMANCE_CHANGES.md#w6) and +3 to +11 % for [GHDM](PERFORMANCE_CHANGES.md#ghdm).
- Ideas that nobody has built: [fps-threads.md](fps-threads.md), [fps-gpu.md](fps-gpu.md), [loading-ideas.md](loading-ideas.md), [stutter-ideas.md](stutter-ideas.md) and [perf-ideas-pc2.md](perf-ideas-pc2.md).
