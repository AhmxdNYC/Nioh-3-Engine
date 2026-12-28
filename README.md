# Nioh 3 Engine

[![Mod downloads](https://img.shields.io/endpoint?url=https%3A%2F%2Fraw.githubusercontent.com%2FAhmxdNYC%2FNioh-3-Engine%2Fbadges%2Fmod-downloads.json&cacheSeconds=3600)](https://github.com/AhmxdNYC/Nioh-3-Engine/releases) [![Latest release](https://img.shields.io/github/v/release/AhmxdNYC/Nioh-3-Engine?label=latest)](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/latest) [![Player reports solved](https://img.shields.io/endpoint?cacheSeconds=3600&url=https%3A%2F%2Fraw.githubusercontent.com%2FAhmxdNYC%2FNioh-3-Engine%2Fbadges%2Freports-solved.json)](https://github.com/AhmxdNYC/Nioh-3-Engine/issues?q=is%3Aissue+label%3Amod-report) [![Crashes solved](https://img.shields.io/endpoint?cacheSeconds=3600&url=https%3A%2F%2Fraw.githubusercontent.com%2FAhmxdNYC%2FNioh-3-Engine%2Fbadges%2Fcrashes-solved.json)](https://github.com/AhmxdNYC/Nioh-3-Engine/issues?q=is%3Aissue+label%3Acrash-report)

> **Warning: this mod has NOT been tested in online co-op.** Use it offline, or at your own risk online. Back up your saves first.

Open-source engine fixes, boss practice add-ons and reverse-engineering research for **Nioh 3 on PC (Steam, game version 3.00.01 or later)**.

> **Unofficial fan project.** Not affiliated with, endorsed by or supported by Koei Tecmo or Team Ninja.
> **No game files are included** in this repository or its downloads (no executable, archives, shaders, dumps or saves).
> **We do NOT condone piracy. You MUST own a legal copy of Nioh 3 (Steam) to use this mod.**
> Back up your saves before installing any mod.
> What was deliberately left out: [PUBLIC_EXCLUSIONS.md](PUBLIC_EXCLUSIONS.md).

## Features

Everything works in the game's memory while it runs. Close the game and it is gone. Each patch turns on only when its
own bytes are in that game file. A patch whose bytes moved stays off.

**Nioh3EngineFix** (engine fix, [`mod/Nioh3EngineFix/`](mod/Nioh3EngineFix/), version 1.8.40 in this source)
- **Real game speed when the update thread is CPU-limited.** Stock Nioh 3 slows the game down when its update thread
  cannot keep the cap's tick rate (CPU-limited; e.g. 108 ticks/s at the 120 cap = 90 % speed). When only the GPU limits,
  stock already runs at full speed (the update thread paces itself; you see uneven ticks per frame, not slow motion) and
  VRR changes nothing. With the mod each update tick advances by its real interval down to a floor (48 ticks/s at the
  120 cap, 24 at 60). Below the cap the step can reach 2.5x the cap's step while the engine's tier flags stay at the
  cap, a combination stock never runs. Pauses itself online.
- **Much faster loading under Proton / Linux** (ROG Ally X: about 96 s -> 38 s per save load, measured on 1.7.23-1.7.25 by chaining two tests; not re-run on the current build). Windows loading is unchanged.
- **Less wasted CPU and power.** Engine threads that spin while waiting are made to sleep; this matters most on handhelds.
- **Optional Extra Performance presets** (off by default, change the look): about +3 % fps with Performance (small image
  changes) and +10 % with Potato (visibly coarser fog, no ambient occlusion; measured on 1.7.59), when the GPU is the
  limit. No gain when CPU-bound (pc2: about 0).
- **Frame generation crash guard for Proton: OFF by default** (`[Patches] FGC = 0`; set `FGC = 1` to turn it on). It
  skips a game copy job that crashes when its texture is missing (vkd3d-proton #2845). It stays off by default on
  purpose: crash logs from frame generation tell us what breaks.
- **Save files page:** switch between save sets with verified backups, from the menu or the title screen.
- **Diagnostics:** hitch logger, load-time stats, GPU/CPU profilers, and a crash/issue report file.

**Menu & Overlay** (`Nioh3Menu`, [`mod/tools/menu/`](mod/tools/menu/) and [`mod/overlay/`](mod/overlay/)): the menu every mod shows its settings in. It works with Engine Fix on or off.
- **In-game mod menu** (F10, Esc x3, or triple-tap Start): every fix switchable live, plain-language help per row,
  tab bar with LB/RB, FPS / frame-time overlay, controller and input display.
- **Game HUD toggles:** hide the whole HUD or single parts (health/Ki, shortcuts, style, stance, guardian, Amrita,
  money, enemy health bars, lock-on marker).
- **Reverse Mods:** one menu row turns the mod off (or back on) for the next start; installers also ship
  "Restore Vanilla Game" and "Put the mod back" shortcuts (Windows and Linux).

**Nioh3BossRematch** ([`mod/Nioh3BossRematch/`](mod/Nioh3BossRematch/), add-on 1.6.0): refight bosses you have
already beaten from an overlay menu, spawning in the boss arena, plus Boss Matches; optional boss-fight logger for modders.

**Nioh3Training** ([`mod/Nioh3Training/`](mod/Nioh3Training/)): boss practice tools: per-boss move lists with move
toggles, frame meter and Ki / I-frame ring meter, practice stats, boss vitals and drills.

**Nioh3AttackNames** ([`mod/attacknames/`](mod/attacknames/)): a live list of your attacks by name on the game picture
(Shift + O, off by default). By Zack7214; basic move names from Bonhomme's Nioh 3 Skill Mod, used with his permission.

**Nioh3HeavierMovement** ([`mod/heaviermove/`](mod/heaviermove/)): less floaty movement. Two sliders shorten the way up and
the way down of your jumps, two more make air attacks and long falls drop faster; jump height and enemies stay the game's own. "Animation speed" plays
everything you do slower or faster (50 - 150 %), "Turn speed" turns you faster while you run, walk or steer in the air, "Turn speed in attacks" at the start of an attack, "Hit stop" sets the short freeze of the few moves that have one, such as Deflect (0 - 200 %). All start at the game's own value. Never active online; the jump, fall and turn sliders also not while transformed.

**Nioh3SoftLock** ([`mod/softlock/`](mod/softlock/)): without lock-on, your attacks and martial arts turn to the enemy the stick points at, in the way of Ninja
Gaiden 1 to 3; stick let go they stay on the one your string is on, and a flick takes the next hit to somebody else. "Forward + button" is toward that enemy, as it is
while locked on. "Reach" sets how far an attack may carry you to somebody just out of reach (0 - 200 cm), "Turn frames" how fast you face him. The game's option to lock on after a hit does nothing meanwhile. The lock-on button, dodges, guard, bow
and guns stay the game's own. Items, talismans, ninjutsu and Guardian Spirit skills are aimed, but never carried. Never active online.

Each mod works on its own; together they share one `dinput8.dll` loader and one menu.

**Do not install these mods together with Lyall's Nioh3Fix.** Both patch the same engine code (frame timing and menu
input), and the combination is not supported.

## What it looks like

![Nioh 3 with the mod menu, frame meter and overlays](docs/screenshots/in-game-overlays-and-menu.jpg)

A live capture from the 1.7.86 build (Windows, 2560x1440, 120 fps): the in-game **mod menu** open on *Display > Game HUD*
(right; every part of the game HUD has its own hide switch plus a master switch, here the whole HUD is hidden), the
**FPS / frame-time overlay** (top left: FPS, frame generation state, frame time, game speed factor), the **controller
display** (faint Xbox-style pad, top left), the **input display** (frame counts and pressed buttons, left), and the Training
**frame meter** (bottom: PLAYER and I-FR rows with startup / active / recovery frames and the colour legend).

### More of the mod menu

| | |
|---|---|
| ![Training tab](docs/screenshots/menu-training-tab.jpg) **Training tab** - train here, summon a boss, freeze / step a fight, reset fight, boss matches. The overlay shows the input display and the ring frame meter. | ![Optimize tab](docs/screenshots/menu-optimize-tab-boss-ring-meter.jpg) **Optimize tab** against Minamoto no Yoritomo - performance presets (CPU / GPU / Game / Frame Gen), with the **ring frame meter** showing PLAYER and BOSS frame data and the colour legend. |
| ![Display tab](docs/screenshots/menu-display-tab-ps-pad-row-meter.jpg) **Display tab** - controller overlay (here a PlayStation pad), frame meter, input display, FPS, time of day, weather, Game HUD. The bottom bar is the **row-style frame meter**. | ![Game HUD](docs/screenshots/menu-game-hud-submenu.jpg) **Game HUD sub-menu** - a master switch plus one switch per HUD element (health / ki, style crest, stance, item shortcuts, guardian spirit, amrita, money, boss bar, minimap, enemy health bars, lock-on marker). |
| ![Camera tab](docs/screenshots/menu-camera-tab.jpg) **Camera tab** - move the camera left / right / up / down, distance and lens, with a one-press reset to the default camera. | ![Saves page](docs/screenshots/menu-saves-page.jpg) **Saves page** on the title screen - "Choose save data" lists your save files with a check mark on the one in use; switch, back up, refresh or open the saves folder. |

## Install

Releases are on the [**Releases**](../../releases) page. The player guide (Windows and Proton / Steam Deck / ROG Ally,
automatic save backups, uninstall) is [release/USER_GUIDE.md](release/USER_GUIDE.md). In short: close the game,
extract the full-install zip (on Linux the one that ends in `-linux.zip`, when the release has it), run `Install-Mod.cmd --game-dir "<Nioh 3 folder>"` (Windows) or
`sh install-mod.sh --game-dir ... --proton-prefix ...` (Linux), and on Proton add the launch option
`WINEDLLOVERRIDES="dinput8=n,b" %command%`.

Free wins you can do yourself: turn **FPS dynamic adjustment** OFF in the game's settings, run your desktop at the
monitor's full refresh rate (the 120 fps option is hidden below 118 Hz), and turn on **Resizable BAR / SAM** if your GPU supports it.

### Antivirus / Windows Defender False Positives

Because `Nioh3EngineFix.asi` is an unsigned open-source DLL that patches `Nioh3.exe` in memory at runtime, Windows Defender's cloud machine learning (e.g. `Trojan:Win32/Bearfoos.A!ml` or `Wacatac!ml`) or third-party antivirus software may occasionally flag a brand-new release before its file hash builds reputation.

- Every release ships with **`SHA256SUMS.txt`** on the GitHub Releases page so you can verify the exact SHA-256 hash of every `.asi` and `.exe` (`Get-FileHash Nioh3EngineFix.asi -Algorithm SHA256`), and 100% of the C++ / C# source code is public right in this repository.
- If Defender quarantines `Nioh3EngineFix.asi`: open **Windows Security → Virus & threat protection → Protection history**, select the entry, and choose **Actions → Allow on device** (or exclude your `Nioh3` game folder).

## Performance: honest numbers

Every number is backed by a capture: [docs/BENCHMARKS.md](docs/BENCHMARKS.md) (controlled A/B results and the
retracted early claims) and [docs/final-bench/report.md](docs/final-bench/report.md) (final build, 2026-10-24).
Why the game runs badly, every optimization tried (including the failures), and what is still open:
[docs/WHY_NIOH_RUNS_BADLY.md](docs/WHY_NIOH_RUNS_BADLY.md).

Final bench, Yoritomo fight, average presented fps, two chunks per arm ("pure-perf" = same-picture fixes only,
"full" = also the optional visual presets):

| Device | FG | Stock | Pure-perf | Full |
|---|---|--:|--:|--:|
| PC: Ryzen 5 7600X + RX 9070, 1440p, Windows | off | 75.84 | 98.46 (indicative, see caveats) | 98.78 |
| PC: same | on | 141.42 | 144.41 | 151.58 |
| PC2: Ryzen 5 5600X + RX 6650 XT, Windows (slow 0.8 GB/s GPU link) | off | 41.72 | 46.87 | 47.32 |
| PC2: same | on | 77.07 | 73.59 | 74.30 |
| ROG Ally X, Bazzite / Proton | off | 34.63 | 32.58 | 39.02 |
| ROG Ally X, same (displayed fps) | on | 42.06 | 44.65 | 52.38 |

Caveats: two chunks per arm (n = 2) in one fight, no error bars or confidence intervals, so no row here is a
statistically significant result; the Ally chunks vary widely (Ally FG off: pure-perf -5.9 % and full +12.7 % are both
inside chunk noise; CPU power unchanged); on PC2 with FG on stock is ahead. Ally "stock" = the mod installed with every
optimization switched off, not a clean game. The PC FG-off gap (+29.8 %) is indicative only: n = 2, not reproduced,
and the earlier controlled same-picture A/B on the PC found 0 to +2.5 %. We plan to re-measure with at least 5
interleaved runs per arm before quoting headline numbers. Tested on AMD hardware only (two Windows PCs and a ROG Ally X); NVIDIA, Intel Arc and Intel CPUs are
untested. Reports from other hardware are welcome; please attach `Nioh3EngineFix.log`.

## Repository layout

| folder | what it is |
|---|---|
| [`mod/`](mod/) | all mod source and offline tests: Layout-2 `Nioh3Engine` loader + `Common/Core.dll`, `Nioh3EngineFix`, `Nioh3Menu` (Menu & Overlay), `Nioh3BossRematch`, `Nioh3Training`, `Nioh3CamKiProbe`, and modular sub-DLLs |
| [`launcher/shrine/`](launcher/shrine/) | **Nioh 3 Mod Forge** — Windows + Linux/SteamOS mod manager (drag-and-drop ASI/DLL/Skins, unified Settings & Keybinds, DLC2 compat & conflict auto-fix) |
| [`tools/modder/`](tools/modder/) | **For other modders:** standalone Address Matcher & AOB Generator (`nioh3_address_matcher.py`) — port code + global RVAs across patches, generate unique AOBs, audit broken patterns, and diff struct offsets (zero dependencies) |
| [`release/`](release/) | installer, uninstall/restore scripts, packaging and release checks, player guide |
| [`tools/saves/`](tools/saves/) | the save-file helpers the Saves mod uses (built into the package by `mod/saves/build.bat`) |
| [`symbols/`](symbols/) | symbol database: about 16,000 named functions, globals and structs in `Nioh3.exe` v2.02 (RVAs only), with x64dbg / IDA / Ghidra scripts |
| [`research/`](research/) | our reverse-engineering notes: renderer (all 11 packages), frame timing, loading, jobs, profiles |
| [`docs/engineer/`](docs/engineer/) | **start here if you are joining as a developer**: setup, symbol database, every mod feature, tests, play-as-a-boss brief |
| [`docs/`](docs/) | benchmarks, final bench charts, why-it-runs-badly report, code map, engine subsystem write-ups, progress charts |
| [`examples/update-check/`](examples/update-check/) | for other tools: check for a new release (GitHub API + mirror), Python and Node examples |
| [`tools/progress/`](tools/progress/) + [`data/`](data/) | scripts and our own address tables that build every chart and the code map from your own copy of the game |

## Decompilation progress

![functions named](https://img.shields.io/badge/functions%20named-6.00%25%20(12679/211206)-orange) ![perf CPU time named](https://img.shields.io/badge/perf%20CPU%20time%20named-100%25-brightgreen) ![GPU passes mapped](https://img.shields.io/badge/GPU%20passes%20mapped-59/59-green) ![renderer understood](docs/progress/renderer_badge.svg)

**In plain words:** 12,679 of the game's 211,206 functions (6 %) have real names so far. Those names cover all of the
CPU time we measured in our profiles, and every GPU pass we captured (59 of 59) points at the engine code that runs it.
The full-game chart stays mostly grey on purpose: we name code that matters for performance first, not the whole game.
This is understanding the engine, not a full source rebuild. Charts as of 2026-10-11, regenerated from `symbols.tsv`.

How to read these numbers: the 6 % counts every name, including machine-made template names (about 3,000
`ScalarDeletingDtor_*` and 1,100 `CallIfSet_*`, plus other shape-based names), so hand-written names are a smaller
share. The renderer percentage includes four very large `EnvParamSchemaFieldSwitch_A-D` functions (about 7 points).
"100 % of profiled CPU time" covers only the published top rows of our profiles, not every sample.

### The whole game

Every function in `Nioh3.exe`, grouped by what the code is for ([docs/code-map.md](docs/code-map.md)). Block size =
code size; green = has a real name, grey = not named yet.

![Full game decompilation progress](docs/progress/full_game.svg)

### The code that costs CPU time

Only the functions that show up in our CPU profiles (ROG Ally + PC, self time). Block size = share of profiled time.

![Performance-relevant decompilation progress](docs/progress/performance.svg)

### GPU time

One GPU capture on the ROG Ally, the 118 most expensive shader buckets (20.7 ms of a 30.1 ms frame). Caveat: the
30.1 ms is a mean over 27 title/menu windows (16.5-20.7 ms) and 11 gameplay windows (mean 62.7 ms); no window is near
30 ms, so the figure is not a gameplay frame. Area = time per frame. Green = shader/pass identified; blue = a faster replacement we kept in private tests (not distributed); red = a
rewrite we tried and dropped. These are ranking numbers from a profiler, not isolated costs.

![GPU time identified](docs/progress/gpu.svg)

### The rendering engine

The renderer on its own: 54,295 functions in 11 packages. **20.7 % of its code (by bytes) is understood.**

![Rendering engine decompilation: % understood by package](docs/progress/renderer_understood.svg)

| Package | Functions | Code | Understood (bytes) |
|---|--:|--:|--:|
| 01 backend (D3D12) | 4,931 | 1,494 KB | 12.1 % |
| 02 materials | 6,694 | 1,575 KB | 9.4 % |
| 03 lighting | 4,932 | 1,002 KB | 26.4 % |
| 04 post-processing | 7,479 | 1,683 KB | 11.6 % |
| 05 frame graph | 212 | 181 KB | 60.4 % |
| 06 resources | 235 | 61 KB | 78.2 % |
| 07 draw lists | 120 | 109 KB | 97.2 % |
| 08 meshlet / geometry | 11,443 | 1,792 KB | 8.5 % |
| 09 volumetrics | 7,041 | 2,830 KB | 42.9 % |
| 10 effects | 5,613 | 1,312 KB | 11.3 % |
| 11 UI | 5,595 | 944 KB | 12.9 % |
| **Total** | **54,295** | **12,983 KB** | **20.7 %** |

Core functions per package (bar = named; the thin bar = nearby functions only guessed to be renderer code):

![Renderer decompilation progress](docs/progress/renderer.svg)

Per-subsystem write-ups (what it does, data structures, hot addresses, threads, costs):
[docs/subsystems/](docs/subsystems/).


## Currently open

Contributor to-do list by area: [TODO.md](TODO.md).

As of 2026-10-29. See section 5 of [docs/WHY_NIOH_RUNS_BADLY.md](docs/WHY_NIOH_RUNS_BADLY.md) for the full list with expected gains.

- First-sight PSO compile hitches (the PSO journal prewarm is built, default off, and promising).
- The single D3D12 replay (dispatcher) thread is the CPU wall on mid-range PCs; frame overlap stays **NO-GO**.
- Ally loading: the remaining Continue window is engine readiness gates, not disk.
- Decompilation of the least understood renderer packages (meshlet, materials, effects, post-processing).

## Help decompile the game

Anyone can add names to the symbol database: no coding needed, just a disassembler and your own copy of the game.
Everything we know is public: the names ([`symbols/`](symbols/)), the reasoning behind them ([`research/`](research/)),
and the tools that draw the progress charts ([`tools/progress/`](tools/progress/)), so you can pick up exactly where we are.
Setup, priorities and how to send a pull request: [CONTRIBUTING.md](CONTRIBUTING.md).


## Building

**Build, test and troubleshoot guide: [docs/BUILDING.md](docs/BUILDING.md)** (toolchain, the `tools\msvc\setup_x64.bat`
shim, which module to rebuild for which change, incremental stamps, tests, the any-build pattern rule).
New developer? Also read [docs/engineer/](docs/engineer/README.md).

In short: each module under `mod/` has its own `build.bat`. The loader, EngineFix, BossRematch, CamKiProbe and the four
`Performance` DLLs build with MSVC (x64 C++ tools) and the Windows SDK. Training and the small `Mods` DLLs build with
zig's clang (`py -m pip install --user ziglang`). Each `build.bat` also runs that module's offline tests. Tests that
check byte patterns need decrypted dumps of your own game install; without them they skip. Mod Forge builds with
`launcher/shrine/build.ps1` (add `-Verify` to run its selftest).

## License and credits

Code and documentation in this repository: [MIT](LICENSE). The overlay font in `mod/overlay/osd_font.h` is
derived from Inconsolata (SIL Open Font License 1.1). Controller display art: see
`mod/Nioh3EngineFix/assets/padviz/CREDITS.txt` (CC BY 3.0 and MIT sources). The release zips include the Ultimate ASI
Loader by ThirteenAG (MIT). Nioh 3 is a trademark of Koei Tecmo; this project uses no game assets.

This work builds on many community mods, tools and write-ups: [CREDITS.md](CREDITS.md).
