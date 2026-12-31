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
