# Shorter loading times: what each loading screen waits for, and what can be cut

Written 2026-12-23. "Measured" = a number from a log of a real game run. "From the code" = read in the game's code, not timed.
"Estimate" and "guess" are marked. Nothing here was run in the game for this note: all numbers come from logs that already existed.
Addresses: `[..]` = game 3.00.02, without brackets = v2.02 (the key in `rvas.json`; the mods find both by pattern).
Test PC: Ryzen 5 7600X, RX 9070, NVMe. "Units" are the game's timer units, 60 = 1 s.

## Built (all off by default)

| setting (Nioh3Streaming.ini if not named) | what it cuts | gain | basis |
|---|---|---|---|
| `[General] SkipStartLogos = 1` (Nioh3SkipLoadPrompt.ini) | the logos and notices at the start | about **10 s per game start** | run in the game on 23 December: the logo screen closed after 47 to 63 ms |
| `[Patches] ShortLoadEnd = 1` | the fixed wait after a finished load | about **1.2 s per solo load** of a mission or world | the wait is measured (1.7 s); the short version is the game's own 0.5 s |
| `[General] ShortDeath = 1` (Nioh3SkipLoadPrompt.ini) | the fixed wait of the defeat screen | about **1.5 s per death** | three deaths in the game: 0.50 to 0.51 s instead of 2.00 s |
| `[Profiler] LoadPhases = 1` | nothing, it measures | - | on by itself with ShortLoadEnd |

LoadPhases writes one line per game start and per load, with the seconds the game waited for a button kept apart:
`LoadPhases #1 game start to title menu: 18.30 s + 20.00 s waiting for a button: before the first screen 7.00 | TitleCampanyLogoMode 2 9.80 | ...`
(numbers from its test, not from the game).

**Proof run.** `load-abba.py` (the owner's test scripts) does all of this. By hand: start the game once with `LoadPhases = 1` alone and once with the two others on too. Compare line #1 (logo step near 0 instead
of about 10 s), then load the same save and compare `mission 15 (last fixed wait)`: 0.5 instead
of 1.7 s. Look at: title screen, its music and the online login as always; no black screen; after a load no missing ground or people in
the first second.

## Start of the game to the title

Measured, 3.00.02, 15 sessions of 2026-12-20 to 23 with our mods (TITLEGATE lines):

| phase | time | what it is |
|---|---|---|
| process start to the first game screen | device at +5.3 to +9.6 s | Windows, copy protection, mods, engine start. How much of it is ours is **unknown**: no log without mods |
| logos and notices | **9.80 to 10.92 s** in 13 of 15 sessions, 5.75 and 5.95 s in two | a fixed list of pictures. From the code: nothing is loaded meanwhile. Why two were shorter is unknown |
| shader list | 0.5 to 1.0 s | real work, 17,156 pipelines |
| shader screen's end | **1.50 to 1.53 s**, always | 0.5 s hold + 1.0 s fade [2A2C150] |
| autosave notice, "press any button" | the player | `[Debug] SkipBootNotice` covers the notice for test runs |
| after the button | 1.0 s | 60 unit timer [1E5B41A] |

How SkipStartLogos works: the logo screen fills its list [2A30384], then its tick [2A3332E] closes the screen when the list is empty. We let
the game fill the list and set its count to 0, so the screen closes by its own path. If the screen is still
there 5 s later, `startskip.cpp` gives the list back and the pictures play.

**The shader screen's 1.5 s stay.** Closing it with the game's own "at once" argument [1E5978A] hung the start, 2 of 2 on 3.00.02 (23 December). Its
steps are in 1E59660. Step 2, work done: close, step = 3, then in the same frame 1E5523C refreshes the numbers. That function opens the
screen again when it is closed [1E5528D, 2A2F434]. With the fade it is "closing" (3) there, with "at once" already closed (0). Step 3 then waits
for "closed" [1E59747] and nobody closes it a second time. Leaving out that one refresh too would let step 4 delete the screen in the next
frame while the fade that 2A2C150 starts anyway is still playing; whether that is safe is unknown, so it is not worth 1.5 s.

## Title or mission to the world

### What the time goes to (measured, v2.02, 278 loads in archived LoadStats / LoadGates logs of October to December)

1. **The loader works at its limit.** In loads with 70,000 or more unpacked pieces, resource manager A had its maximum of 10 requests in
   flight for 87 % of its busy time (middle value, n = 73) with about 540 requests waiting, and was busy 76 % of the load.
2. **Then a fixed wait.** From the last loader work to the end of the load: middle value 1.7 to 1.8 s, the same at under 8 ms and at over 19 ms
   per frame, so it is a clock. It is step 0Fh of the load sequence, 223C308 [24BE804]: 100 units, or 30 when a check of the game
   (25331C [15F1F0]) says no, plus 60 for one kind of mission (C0h, unchanged by us). Only then the game's stop flag is cleared.
   This is what ShortLoadEnd shortens. What the check means is unknown; most long loads in our logs took the 100. Short trips (under 20,000
   pieces) have no such wait.
3. **The readiness checks only follow the loader.** Held times in five PC sessions: area list (G2) 2.7 to 24 s, area objects (G8) 0 to 13.6 s, characters
   (G5) 0.4 to 10.7 s. Each one passes when the loader has delivered; none is a wait of its own.

This **corrects research/loading-bottleneck.md**: there (1.7.16) 14.6 to 16.3 s of a 25.8 s load came after the loader was done, and G5 / G8 were the
suspects. The later logs of the same kind of load have 1.7 s there and 10 to 14 s in all. Guess: the rest was the tip page waiting for a button, which
Skip Load Prompt presses now.

On 3.00.02 (LOADTIME lines, December): normal loads 8.1 to 16.6 s, 2.8 to 6.9 GB read, 42 to 112 CPU seconds; short ones 0.7 to 3.8 s. Four outliers
of 45 s to 23 min are unexplained; the window includes time the player waits.

### Frame rate while loading: a lower limit makes loads slower (built, measured, removed)

**Do not build this again.** `[VRR] LoadCap` held the game at 60 fps only while it loaded. Measured in the real game on 23 December 2026, 3.00.02, it
made each load about half a second slower:

| load | without | with the 60 fps limit |
|---|---|---|
| map 7356 | 5.42 s | 6.01 and 5.83 s |
| map 13587 | 5.84 s | 6.46 and 6.29 s |

The idea came from an older comparison (v2.02, mods 1.8.17, 4 starts each), where the whole game ran at 60 fps or without a limit
(about 160 fps): title to world 10.2 to 10.5 s against 13.7 to 24.3 s. It does not carry over to a limit during the load alone. Why is unknown.
The code is in commit 287aa311d.

### Processor time

The same load took 53 to 102 s in 8 sessions where the game got only 3.4 to 3.7 cores (`c4_102556`, `dd102727`; why is not in the logs), and 54 and 70 s
in one session group at 10.4 cores (`f7507`). With 7 to 8 cores it takes 10 to 14 s. Loading is limited by the processor here, not the drive.

## Fast travel and shrines

From the code: its own timers are under 0.5 s in all (5 + 20 units of fade), and the wait after the load is 0 for shrines. The rest is loading.
Measured: 8.3 s for one shrine trip (n = 1). ShortLoadEnd does not touch it.

## Death and respawn

A respawn at the same place is mostly a short load: 0.7 to 1.2 s (measured, about 40 loads under 6,000 pieces; which of them were deaths is not marked in the logs).

What happens between the death and the world, from the code (3.00.02), **not timed in the game**:

| part | time | where |
|---|---|---|
| **fixed wait**, with the 0.5 s fade-in of the "defeated" screen inside it: both start in the same frame | **2.0 s** (120 units) | death sequence 223A15C [24BBA68], fade in step 0, wait in step 2, `comiss` with 120.0 at [24BBB3C], v2.02 223A234 |
| the retry page opens, waits for the page or a button | the player | step 3 |
| the load: mission step 17h, then straight to step 8 when the world stays | short, 0.7 to 1.2 s if the loads above are deaths | [24BC8C0] |
| the fixed wait after a load (step 0Fh) | 0, 0.5 or 1.7 s, **open** | step 0Dh can go there [24BE2DA], but the short loads in the logs have no room for 1.7 s |

- Built: `[General] ShortDeath = 1` in Skip Load Prompt (mod/skiploadprompt/shortdeath.cpp), off by default, not online. The wait ends after 0.5 s, when the
  fade-in is done: 1.5 s sooner, three deaths in the game: 0.50 to 0.51 s. From the code nothing is loaded during the wait.
- Only the player's own defeat. The game runs the same sequence, with the same wait, when a script ends the mission as lost without the player's
  defeat (it sets the same state byte, [1179B6C]). So each frame of the wait asks the game's own test for "player defeated", 5508F0 [586308], from which the
  game sets that byte every frame. If it says no, the 2.0 s stay. The compare exists only in this sequence; no other wait uses it.
- Log: `ShortDeath: the defeat screen waited 0.50 s (short)`, or the reason why the game's own wait was kept.
- If the last row turns out to be 1.7 s, ShortLoadEnd already takes 1.2 s off each death. One death with LoadPhases on answers it.
- Leaving a mission has its own ending with only a 0.5 s fade [24BC55C]; co-op has another one [24BF244]. Neither was looked at further.

## Boss Matches and Boss Rush trips

Measured: going to an arena in another world took 27.4 s, of it 15.8 s waiting for the new world (step 5) and 7.5 s for its second pass (step 8), then
about 1.2 s of fixed timers. With the arena loaded ahead during 27 s in the menu it was 1.0 s, but the user does not want to wait in the menu. A test
build that loads only the arena: about 9.4 s (n = 1). These trips use the same sequence, so ShortLoadEnd should apply (from the code, not measured).

## Open ideas, in order

1. **More loader threads together with a higher limit**: `TSY = 6` (Streaming) with `LC = 32` (EngineFix). Both settings exist. Alone the higher limit gains
   nothing: `LC = 1` had 15 instead of 9.6 requests in flight and took longer (11.3 instead of 8.7 s busy), because 3 threads do the steps. The pair was
   never measured. No estimate.
2. **Inflate** (on since 24 Dec; test harness: half the time per chunk of the game's own code, same bytes, not yet timed in a load): unpacking costs 3.5 to 6 CPU seconds per load. Since the load is limited by the processor it may give up to 1 s (estimate).
3. **Shaders while the logos run**: useless once SkipStartLogos works, at most 1 s otherwise.
4. **The first 17 to 34 s of the start**: needs one start without mods to know our share.

## Tried or ruled out, do not repeat

| idea | why not |
|---|---|
| Creating pipelines ahead of a load | under 0.01 CPU seconds of it fall into a load |
| `LC`, `LW`, `GL1` alone on the PC | 25.3 to 26.4 s with and without |
| Tuning file reads on the PC | about 110 MB/s on a drive that does GB/s |
| `EP`, `SR` on Windows | only help under Proton, there a lot: 96.0 to 47.3 to 38.5 s |
| Skipping the "loader busy" check (G9) | step 5 ends 8 s sooner, step 6 waits those 8 s |
| Skipping the wait of step 6 too | the game hangs in step 0Fh |
| Taking the loading picture away early (CoverReleaseMs, NearArenaOnly) | 30 to 40 s of black screen |
| Shorter 120 unit limit for "character ready" | never reached on the PC |
| Online timeouts (OJ, HT) | no gain found |
| Loading the arena while the player waits in the menu | not wanted |
| Fast travel's own timers | under 0.5 s in all |

Sources: research/loading.md, research/loading-bottleneck.md, research/loading-ally-fixed.md, docs/BENCHMARKS.md and our own raw logs, which are not public.
