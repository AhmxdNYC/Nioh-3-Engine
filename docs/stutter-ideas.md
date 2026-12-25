# Stutter while playing: what the data shows and what is worth building

Scope: freezes and frame spikes during play. Loading times and steady CPU load are other lists.

"Measured" is a number read from a log, a capture or a test. "Estimated" is a guess, and says so.

## Data used

| Name | What it is | Game / mod |
|---|---|---|
| A | Logs of real play on the main PC (6 cores, RX 9070), 22 and 23 December 2026, four sessions: HITCH lines (every gap over 100 ms) and the worst frame per 30 s | game 3.00.02, mod 2.0.28 |
| B | Cold start with empty shader caches, scripted input, 11 December 2026 (hitchwhy-183019) | game 2.02, Engine Fix 1.8.80 |
| C | PresentMon capture, 401 s, 28 October 2026 (perfmon/live-1254.csv) | game version not recorded |
| D | Searches timed on a copy of the 3.00.02 code in memory, PC busy with other work | game 3.00.02 code, no game running |
| E | Older notes: `docs/NIOH_3_PERFORMANCE.md`, `docs/BENCHMARKS.md`, `docs/final-bench`, stutter and pipeline notes of October 2026 | game 2.02 and older |

The logs stay on the PC they were made on. Named folders without usable data: walkhitch-152017 (both runs stopped before the game
started), hitchwhy-183323, stallstack-184364, gpustall-181522 and the two live-stall folders (only mod builds, no logs), and
assetlog-toggle-build.log (a build log).

## What the data shows

- **Fights are mostly clean on 3.00.02 (A, measured).** The worst frame per 30 s is usually 12 to 25 ms, at times 30 to 50. No gap over
  100 ms was logged in a fight. The gaps over 100 ms are at start, in loads, at exit, and **the first time a mod feature is used**.
- **The first Boss Rush start of a session froze the game for 159 to 342 ms (A, measured), 6 of 6.** None of the 17 later starts did.
- **The first "Fight again" of a session froze it for 239 ms (A, measured, one case)**; the second had no logged gap. No loading, no disk reads.
- **Shader and pipeline creation was no source of hitches on this PC (A, measured).** The learned pipelines take 16 ms in total at the
  title, the longest single one 0.4 ms.
- On the old game version, C has 21 frames over 50 ms in 401 s, and B has gaps of 100 to 900 ms during play with the CPU nearly idle.
  **Their cause is not established**, see "The long freezes of the old game version" below. The same shape is not in the fights of A.

## 1. Look up game addresses before they are needed (built)

**Cause.** The mods' address table is for game 2.02. On any other version the first use of each address searches the whole game code, on
the thread that asks, often the game's own. Most small mods never fill the table ahead.

| | Value | Kind |
|---|---|---|
| One search | 51 to 55 ms on average, 122 to 200 ms at worst | measured, D |
| All 320 addresses in one search | 527 to 645 ms, once per game start, on a low priority thread | measured, D |
| Each further mod | 0.1 ms, it copies the result | measured, D |
| Different answers from the old way | 0, on the code of 3.00.02 and 3.00.01 | measured, D |
| Gain: first Boss Rush start | up to 160 to 340 ms less | estimated: the freeze is measured, that the searches are all of it is not |
| Gain: first "Fight again" | up to 240 ms less | estimated, same reason |

**Built:** `mod/common/addr_ahead.h`, used by 13 mods and Training, on for everyone. A mod's tick waits until its addresses are known
(`GrTickAdd` in `gamerva.h`), and a miss is final after that, so a tick never searches. `mod/tests/run_tick_thread.py` checks both
with the real mods. `AddressesAhead = 0` under `[Speed]` in a mod's own ini brings the old way back for that mod. The key is only for tests
and support, so no ini or menu lists it. Not checked in the game yet: the steps below.

**Game function 135B78, which some mods log as "not found" (settled, measured on the code of 3.00.02 and 3.00.01).** It is the game's
"find character by id": it only reads a sorted list and checks for null. It is at 637C4 in both. The search pattern was exactly the
first 12 bytes of it, and the Bosses tool overwrites those 12 bytes with its hook, so every mod that looked later found nothing. Training
and Combat already call it on this game version. **Repaired:** the pattern now lies behind those bytes and has one match in both
versions. This is on without a switch, and three things work again that were silently off:

- Arena Trips removes the arena's own copy of the boss, as it did before it became its own mod (log of 20 December: one removal, the fight
  went on). This changes the game, so look at it in the check.
- Tokoyami Watch names the boss in its log; Arts Proficiency starts a new count at a boss fight while its panel is on. Both only read.

**Check in the game:** `first-use-check.py` (kept with the test scripts outside this repo) sets the key in every mod's own ini, lists the
steps and reads the logs. Good: "addresses ahead: N of M known", and no HITCH line at the first Boss Rush start and first "Fight again".
On the logs of A it finds the six known Boss Rush freezes and the one at "Fight again". Also: no second boss in the arena, and no wanted boss missing.

## 2. Keep the learned shaders over a game update (built, idea from the Ally list)

**The claim is right for game updates.** The file of learned pipelines was thrown away whenever the game's exe changed, although every
record carries its own shader code and is matched by its full content (`mod/perf/psojournal_file.cpp`, OpenJournal).

**It is only partly right for new installs.** Nothing in the updater names the file (read in the code, not tried). A clean install moved it to the backup with the rest
of the old folder; it now takes the file along (`release/clean_install.py`, up to 64 MB), but not the start-up library beside it (up to 1 GB, made anew at the next start).

**Built:** `PJ_KeepOverUpdate` in Engine Fix, on by default since `perf/review-gpu`. Only a changed exe is accepted; another graphics device class or file
format still starts over. So does a file over half its size limit: old records are never removed one by one, and in B a full file
(63.8 MB) stopped learning. The second store (`PL`, start-up pipelines) stays tied to the exe.

**Gain:** not measured. On this PC about zero, as nothing hitches there (A). On a second PC in October (E) first-use pipelines
cost 102 to 448 ms at boss kills, so a slower PC may gain in the first session after an update (estimated). How many pipelines
stay the same over a real update is unknown.

**Check in the game:** only possible at the next game update: the log says "the learned pipelines are kept", and "PJH on: handed" is above 0.

**Now to be seen in every log:** the `stats/s PJ:` line ends with "built in play N: X ms, max Y, Z of 5 ms or more". That is the time the game
really waited for new pipelines after the start-up list; ones handed over ready are not in it. It also comes with `PJ = 0`, for comparing. The freeze lines
("shader_compile", "pso N") no longer count a pipeline that was handed over ready.

## 3. Write Engine Fix's log off the calling thread (not built)

Engine Fix writes and flushes each line on the thread that logs it (`mod/Nioh3EngineFix/src/ef_runtime.cpp`, Log). The other mods already
use a writer thread, after one log write held the game thread for 0.55 s (measured earlier, `mod/common/mod_base.h`).
The `GPUOPT: VRS` report wrote about 280 lines every 10 s in play, 37 MB in 78 minutes (A, measured), from a watch thread. Since
`perf/review-gpu` it is one line every 30 s; the rest needs `[Perf] VrsReport = 1`.

**Gain:** unknown; no slow frame has been tied to it. Fewer disk writes for certain. **Cost:** small, but the crash log must still get its
last lines. Best next step, and shortening the VRS report is the cheap half of it.

## 4. Hand the same learned pipeline over twice (not built)

About 30 creates per session found no learned pipeline although 28 of them were known (A, measured). Probably the game creates the
same one again after the first was handed over (guess). **Gain:** under 0.4 ms each on this PC (from the longest measured create), so not worth
doing before a PC with slow creates shows it.

## The long freezes of the old game version (B): one log line added

What the log shows about the gaps of 400 to 900 ms during play (measured):

- The graphics queues had finished early in the gap and got no new work until its end. The log's own verdict "gpu-wait" is wrong here.
- The main thread was in its 1 ms retry loop for almost the whole gap (800.7 of 819.4 ms in one): it waited for the game logic of the frame.
- No pipeline was made, at most 2.5 MB was read, 0.3 to 0.5 CPU cores were busy, and memory was far from full.
- Seven of the gaps touched about 45 MB of new memory (10,200 to 11,500 page faults), the others none.
- The capture stopped at 160 threads, all asleep, and never listed the logic threads (`KIDSTaskScheduler*`).

So the logic was held up, and the data cannot say by what. The 45 MB could be an autosave (guess, the save file is 9.4 MB).

**Built:** `[Debug] HitchWho` in Diagnostics, Off by default, needs `HitchLog`. When no frame has come for 250 ms it writes one `HITCHWHO` line
while the freeze is still on: which threads are busy, and where the main thread and the logic threads stand. It stops those threads for
a moment to read them, and writes at most 60 lines per start. Not tried in the game yet.

## Tried before and rejected (E)

- Creating pipelines outside the game's lock: no gain.
- Creating them in the background and skipping the draw meanwhile: changes the picture.
- Handing over learned pipelines, four launches on the main PC: no create took 1 ms or more in any of them, so there was no hitch to fix. It
  stays on for slower PCs.
- Autosave as a cause: not seen as a hitch.
- Overflow of the upload memory: never measured, so neither a cause nor ruled out.
- The Ally in steady play: no spikes found; it is limited by the GPU.
