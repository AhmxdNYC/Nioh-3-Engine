# Every performance change

This page lists every change we have made to make Nioh 3 faster, also the ones that are off, gone or never worked. For settings and what limits the frame rate read the [Nioh 3 performance guide](NIOH_3_PERFORMANCE.md).

- There are **{TOTAL} entries**: {ON} on ({AUTO} of them only for some PCs), {OFF} off, {REMOVED} removed and {REJECTED} rejected. An entry can cover a few switches that belong together.
- **{YES} were measured in the game** in some way. {PART} have only a figure from outside the game, from a group of changes, or an estimate. {NO} have no measurement.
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
