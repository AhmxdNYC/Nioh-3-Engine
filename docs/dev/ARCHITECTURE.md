# How the mods are built (Architecture 3.0)

For anyone who wants to understand the code or change it. First what went wrong with the old structure, then how Architecture 3.0 works now, how a single-mod update ships in ~1.5 minutes without rebuilding any other DLL, and how to add a mod.

**In short**

- Until December 2026 most of the code sat in one mod, Engine Fix. It also held the menu, the overlay and the crash reports, so every other mod needed it.
- Now there are three layers: **Core** loads things, **tools** do shared work, **mods** are what the player switches on and off.
- A mod works alone. It may use another one only through a link written in its `manifest.ini`. A link that is not written down stops the commit and the build. So does a new link from one mod to another until the project owner has said yes to it.
- **Manifest-driven menus & controls:** every mod defines its own toggles, sliders, lists, keybinds, color pickers, text/copy rows, sub-pages (`Type=page`, `In=`), folds (`Fold=`), conditional grey-outs (`When=`, `OffWhile=`), combo rows (`ForCombo=`), and `[Hotkey]` entries right inside `mod/<X>/manifest.ini` — zero edits to the Menu tool or Mod Forge.
- **Zero-extra single-mod shipping (Arch 3.0):** updating one mod all the way to `smoke.py` touches and builds **only that 1 mod** (+ runs its `Combo=` / `Uses=` partner mix checks). Pack version (`release/VERSION` + runtime `manifest.ini` `Version=`), patch notes (`mod/tools/menu/patchnotes.dat`), and content-based `ini_defaults_gen.h` never force unrelated DLLs to recompile.
- Every place in the game is found by its bytes, not by a fixed address, so the same files work on more than one game version.

Numbers on this page come from `py -I tools/arch/arch.py snapshot`, counted on the commits named with them. "Arch 3.0" is commit `61d793ce9` of 28 December 2026.

[The past](#the-past) · [Now (Architecture 3.0)](#now) · [Single-mod update to smoke-ship](#single-mod-update-to-smoke-ship) · [One action, all the way down](#one-action-all-the-way-down) · [Finding places in the game](#finding-places-in-the-game) · [The link check](#the-link-check) · [Add a mod](#add-a-mod) · [Where to read on](#where-to-read-on)

## The past

![Before the split: Diagnostics, Frame Pacing, Streaming, Shaders, the meters, Training, Jumpscare, Arena trips and Player Log all depend on Engine Fix, and three examples of what broke](diagrams/past.png)

[SVG](diagrams/past.svg) · [Excalidraw source](diagrams/past.excalidraw)

It started with four DLLs: Engine Fix, Training, Boss Rematch and a camera tool. In v1.8.23 (18 November) Engine Fix was 62 % of the code, and the four had 158 links between them.

Then the DLLs were divided, but not the code. A month later there were 28 DLLs, with 546 links between 27 modules. 298 of those pointed at Engine Fix, and 353 were written down nowhere.

### What broke because of it

| What happened | Why | What changed |
|---|---|---|
| Engine Fix off meant no menu, no FPS counter, no messages and no crash report, for any mod | All of that was code inside Engine Fix | Menu and overlay became a tool of their own (`70cdea3a9`), the menu starts without Engine Fix (`386f4d8ba`), and so do reports (`8fc45807b`) |
| Settings of the Streaming mod were kept in Engine Fix's ini file | Engine Fix drew the 26 rows from its own list and handed its own ini to Streaming | Streaming owns its rows and its file (`380e2d00e`, `0a5435387`) |
| Diagnostics could only read the load counters through Engine Fix | No other way to reach another mod's data | Streaming offers them as the service `streaming` (`ef87c4b72`) |
| Three features were off without a word | A mod looked for a game function by its first 12 bytes. The Bosses tool had already put its own hook over exactly those bytes | The search uses bytes behind the hook ([stutter-ideas.md](../stutter-ideas.md), section 1) |
| The game hung at the start on Linux | Two of our modules waited for each other, see below | No mod calls another one while Windows is still loading it (`7d7bfcdaa`) |

**The hang in detail.** Windows calls a DLL's `DllMain` while it holds a lock of its own, the loader lock. Training called the Trips tool from there and waited for our log lock. A thread of Trips had the log lock and asked Windows for its own file path. Under Proton that waits for the loader lock. Neither could go on.

Microsoft warns about this case: a `DllMain` that waits for other threads [can cause a deadlock](https://learn.microsoft.com/en-us/windows/win32/dlls/dynamic-link-library-best-practices). Today Core starts the mods from a normal thread, and a test reads every `DllMain` and what it calls.

### What the split changed

![Links from mod to mod fell from 422 to 13, undeclared links from 353 to 0, Engine Fix from 61.9 to 14.4 percent of the code](../perf-charts/architecture.svg)

| | 18 Nov, v1.8.23 | 20 Dec, before the split | 25 Dec, Arch 2.x | 28 Dec, Arch 3.0 |
|---|---|---|---|---|
| Commit | `470bf8ef2` | `91fdfa2c0` | `407c95618` | `61d793ce9` |
| DLLs | 4 | 28 | 53 | 51 |
| Modules | 4 | 27 | 48 | 46 (29 mods + 16 tools + Core) |
| Links between modules | 158 | 546 | 531 | 545 |
| of those from mod to mod | not counted | 422 | 48 | **13** |
| Undeclared links | not known | 353 | 0 | **0** |
| Owned files leaking rebuilds (`test_isolation`) | — | — | — | **0 / 2,879** (`G1=0`, `G4=0`) |
| Lines in Engine Fix | 77,529 | 118,094 | 49,892 | 50,334 (14.4 %) |
| Lines in all mods | 125,187 | 224,931 | 306,226 | 349,040 |

The number of links hardly moved. What changed is where they go: to tools and Core instead of from mod to mod.

The price: more files, more small interfaces to keep stable, and more code in total. Part of the growth is new mods.

## Now

![Three layers: 31 mods on top, 16 tools below them, Core at the bottom, then the game. On the right the manifest, the link check and Mod Forge](diagrams/present.png)

[SVG](diagrams/present.svg) · [Excalidraw source](diagrams/present.excalidraw)

### The loader and Core

Folder: `mod/n3engine`. `Nioh3Engine.asi` is the only file the game's ASI loader starts. It loads `Core.dll`, then the tools, then the mods in the order of their `Order=` line. It has no features of its own.

- **A broken mod does not take the others down.** A DLL that is missing or crashes while starting costs one log line, and the rest goes on.
- **Most mods switch on and off while the game runs.** Core calls `Nioh3Mod_SetEnabled` in the mod.
- **A few modules must be ready before the game's own code runs.** They say `BeforeGame=1`, and the game waits for them for at most 10 seconds.

Core gives every module one table of functions, [`core_api.h`](../../mod/n3engine/src/core_api.h):

| Functions | What for |
|---|---|
| `log`, `ini_int` | Write a log line, read a setting |
| `sig_scan`, `game_base` | Find a place in the game |
| `svc_publish`, `svc_get` | Offer a service, ask for one. No answer is a normal answer |
| `svc_acquire`, `svc_release` | Tell a tool that you need it now. It sleeps while nobody does |
| `hook_claim`, `hook_owner` | One owner per patched place. A second one is refused and logged |
| `tick_add`, `tick_remove` | Run once per frame. One shared hook, and a crash switches off only that function |
| `ctx_set`, `ctx_get` | Small shared values with a name |
| `mod_flag`, `mods_changed` | Is a mod on, and has that changed |

The table only grows at the end. A mod built for an older version still finds everything in its old place.

### Tools

Folder: mostly `mod/tools`. A tool is work that several mods need. The player does not see it as a mod, and it does nothing until a mod asks.

| Tool | What it does |
|---|---|
| Menu, MenuUi | The menu in the game, the overlay and the FPS counter, and the parts pages are made of |
| Input | Controller and shortcuts |
| GameState | Is a menu open, is the game paused or loading |
| Reports | Crash and problem reports |
| Present, Pso | The finished frame, the shader pipelines |
| Combat, Bosses, Frames, Trips | Hits and Ki, boss list and summoning, frame data, the way to an arena and back |
| Probe, Ktgl | Counters for the profiler, the engine's timers |
| Player Log, Tokoyami Watch, TestKit | Notes for reports, a watcher for one problem, helpers for developers |

A service is a small table of functions, described in one header in [`mod/shared/abi`](../../mod/shared/abi). `tools/abi_lock.py` stops a change that would break mods built against the older header.

### Mods

31 of them, one folder each below `mod/`. Engine Fix is one of the 31 and holds only performance and game fixes. Every mod has a `manifest.ini` with its name, DLL, settings, the tools it uses and its menu rows. No list of mods is kept by hand anywhere else.

### Combos

A combo is a bonus the player gets while two mods are on. It is never a need: without the partner each mod works as before.

| Mods | Bonus |
|---|---|
| Boss Rush + Weather | Random weather for each fight |
| Boss Rush + Style Meter | Score and rank on the final card |
| Boss Match + Style Meter | Rank card after the fight |
| Camera + Soul Cores | The camera follows big forms |
| Combat Colors + Style Meter | Colours follow your rank from S on |
| Soul Cores + Style Meter | Style points for soul core forms |

The Mod Combos page has a switch for each. 12 more pairs of mods read a shared value through Core without a bonus of their own, for example whether a practice fight is running. How to add a combo: [MOD-COMBOS.md](../engineer/MOD-COMBOS.md). A new one needs the project owner's yes first.

### Menu and Mod Forge

The **menu in the game** holds the live settings. Every mod's own `manifest.ini` declares its entire UI (`mod/shared/n3manifest.h`): `toggle`, `slider` (`Min`/`Max`/`Step`), `list` (`Items=`), `key`, `color` (swatch + H/S/B sliders + `Sets=all`), `text`, `copy`, `page` (including `In=` sub-pages, `Fold=` sections, `Category=`, `Order=`, and `Key=page.<Mod>` for custom-drawn pages), conditional states (`When=`, `OffWhile=`), combo rows (`ForCombo=`), and `[Hotkey]` definitions. The Menu tool also loads shipped `mod/tools/menu/patchnotes.dat` at runtime and dynamically discovers third-party plugins (`.asi`, `plugins/*.dll`, `.shrine-off`) with zero hardcoded mod names (`test_no_mod_names.py`: 0/107).

**Mod Forge** (`launcher/forge-app`, `launcher/forge-core`) is the desktop app for Windows and Linux. It decides what gets loaded, installs and updates. It reads the same manifests (including `Version=` at runtime) and writes the same ini files, and never touches the running game.

## Single-mod update to smoke-ship

Architecture 3.0 removes the last five release-time couplings so updating a single mod `X` all the way through build, test, incremental packaging, and `smoke.py` never rebuilds any other C++ module.

![Architecture 3.0 single-mod edit to smoke-ship pipeline](diagrams/arch3-single-mod-ship.svg)

![Architecture 3.0 single-mod release speedup compared with pre-3.0 and full rebuild](../perf-charts/single-mod-ship.svg)

### Why untouched DLLs never rebuild

1. **Pack version (`release/VERSION` + runtime `manifest.ini` `Version=`):** Engine Fix, Menu, Reports, and Mod Forge read `manifest.ini` `Version=` at runtime instead of compiling `MOD_VERSION` into `Nioh3EngineFix.dll`.
2. **Patch notes (`mod/tools/menu/patchnotes.dat`):** `tools/gen_patch_notes.py` writes a shipped runtime data file beside `Nioh3Menu.dll`, so new release notes never recompile the Menu tool.
3. **Content-based `INI_DEFAULTS_REV` (`tools/gen_ini_defaults.py`):** `Nioh3Training` and `BossRush` only advance their migration revision when their own shipped `.ini` defaults actually change.
4. **Release-aware `one_mod` + Mod Combos (`tools/fastrel/fastrel.py`, `release.py`):** `release/VERSION`, release notes, `patchnotes.dat`, and `Version=`-only manifest bumps are recognized as non-C++ release metadata. `fastrel` keeps `one_mod` active, builds **only mod `X`**, runs `X`'s own tests plus `matrix:mods --only` for `X` and its `Combo=`/`Uses=`/`Requires=` partners, and skips unrelated suites.
5. **Incremental zip + `--reuse-forge` (`tools/fastrel/package.py`):** `package.py` swaps only `X`'s rebuilt binary and changed text files into the zips, raw-copying every untouched DLL byte-for-byte, reusing Linux Mod Forge (0 s Linux CI), and reusing `Nioh3ModForge.exe` when `launcher/` did not change.

### Measured end-to-end proof (live scratch smoke-ship of `mod/weather`)

| Stage | Result | Measured |
|---|---|---|
| Build (`mod/weather/build.bat`) | Only `Nioh3Weather.dll` built (`45/46` DLLs skipped) | `37.9 s` (cold; `~1 s` warm incremental) |
| Incremental `package.py` + `stage_layout2.audit` | `1/120` combined & `1/141` manual-setup member new (`Nioh3Weather.dll`); `140` flat assets reused byte-for-byte | `1.29 s` |
| Real `tools/fastrel/smoke.py` (`updater.py` 2.0.28 → 2.0.29) | `128/128` installed files matched manifest SHA256; `21/21` player `.ini` files preserved untouched | `0.92 s` |
| Full pipeline at 6 workers (vs `--full` ~30.5 min / Pre-3.0 ~20.0 min) | `1` build + `45` fast guards/combo checks + incremental package + `smoke.py` | **~1.5 min (~15×–20× faster)** |

### Exact 4-step workflow (for contributors & AI agents)

```
1. Edit only mod/<X>/...  (never touch MOD_VERSION in dllmain.cpp or patchnotes_gen.h)
2. py -I tools/fastrel/fastrel.py run
3. py -I tools/fastrel/bump_release.py --version X.Y.Z --notes release/notes-vX.Y.Z.md
4. py -I tools/fastrel/release.py --version X.Y.Z --prev-version PREV --sitelive <SITE_DIR> --news "X.Y.Z: ..." --reuse-forge
```

## One action, all the way down

The player switches on "Random weather" for Boss Rush.

![A sequence from the menu over Mod Combos, the ini file, Boss Rush, Core and Weather to the game, and what happens when a part is missing](diagrams/one-action.png)

[SVG](diagrams/one-action.svg) · [Excalidraw source](diagrams/one-action.excalidraw)

1. The Menu tool passes the press to the page of Mod Combos, which writes `RandomWeather=1` into Boss Rush's ini file.
2. Boss Rush reads its ini again within half a second.
3. At a fight it asks Core whether the combo is on, and for the service `weather`.
4. It asks Weather for rain, and repeats that every second.
5. Weather writes the sky in every frame. It alone touches that place in the game.
6. When the run is over, Boss Rush gives the weather back. If it crashes or is switched off first, the loan ends by itself after 3 seconds.

## Finding places in the game

Players have different versions of the game: 3.00.02, 3.00.01 and the older 2.02. With each update the functions move. So we do not write down where a function is, but what it looks like. This is how Weather finds the call that sets the sky:

```
E8 ?? ?? ?? ?? 33 DB C7 86 CC 00 00
```

`??` stands for bytes that change with every version, such as the distance of a jump.

1. The patterns of a mod are in its `rvas.json`. The code asks with `Grva(0x39B67D)`: "the place that was there in 2.02".
2. On 2.02 the answer is known. On any other version the pattern is searched.
3. The pattern has to match **exactly once**. Not found or found twice gives 0.
4. On 0 that feature switches itself off, writes one "skipped" line in the log, and everything else runs.

The rules: no fixed addresses, and no "only if the version is X". A pattern must not lie under a hook, ours or anybody else's; that is the lesson from the 12 bytes above. `py -I tools/check_fixed_rvas.py` looks for fixed addresses, and `tools/anybuild_patterns.py` checks that patterns are unique on the supported versions. More in [BUILDING.md](../BUILDING.md), section 6.

A pattern can still break when an update rewrites the function itself. Then someone has to look at the new code.

## The link check

`tools/arch` reads the source and lists every way in which one module touches another: a call into its DLL, a service, a shared value, its ini file, its source files, a hook at the same place in the game. Then it compares the list with the manifests.

| Where | What happens with an undeclared link, or one from mod to mod without the owner's yes |
|---|---|
| Commit | The hook refuses it. Install it once with `sh tools/hooks/install.sh` |
| Build | `mod/shared/link_check.bat` is the first step of every `build.bat`. The DLL is not built |
| Test run | `guard:arch`, `guard:links` and `guard:isolation` fail |

When a change would tie two mods together, the check prints **STOP: ASK THE USER**. "The user" is the project owner. Declaring the link is not enough: every link from one mod to another needs an entry in `tools/arch/mod_links.json` with the date and the owner's own words, and their answer in the commit message. Links from before this rule stand there in a list of their own, not approved by anybody. A link to a tool needs no yes, so the usual way is to put the shared part into a tool.

```
py -I tools/arch/arch.py check               is everything declared
py -I tools/arch/arch.py explain BossRush    what it needs, what needs it, what happens when it is off
py -I tools/arch/arch.py links --mods        links from mod to mod
py -I tools/arch/arch.py ui                  the map as a window
```

What it cannot see: addresses and names that are only put together while the game runs, and byte patches inside generated tables. Details in [ARCH-TOOL.md](../engineer/ARCH-TOOL.md).

## Add a mod

A good one to copy is [`mod/weather`](../../mod/weather): one C file, a manifest and a build script. Set up the tools with [SETUP.md](../engineer/SETUP.md) first.

**1. Make a folder below `mod/`** with a `manifest.ini`:

```ini
[Mod]
Name=MyMod
DisplayName=My Mod
Description=What the player gets
Version=1.0
Dll=Nioh3MyMod.dll
Ini=Nioh3MyMod.ini
IniIn=mod
Uses=Reports
LiveToggle=1

[Row]
Type=toggle
Label=Do the thing
Section=MyMod
Key=Thing
Default=0
Help=One sentence for the player.
```

The `[Row]` is all it takes for a switch in the menu and in Mod Forge. All keys are explained in [`mod/shared/n3manifest.h`](../../mod/shared/n3manifest.h).

**2. Write the entry point.** The first line of the log is a must, and so is a reason when the mod cannot work:

```c
__declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    const Nioh3CoreApi* core = (const Nioh3CoreApi*)api;
    N3_START_LOG(Log, api);                       /* "MyMod 1.0 started, on" */
    combat = N3SvcGet(core, N3_COMBAT_SVC, 1);    /* may be NULL: go on without it */
    ...
}
```

With `LiveToggle=1` it also needs `Nioh3Mod_SetEnabled`, which puts everything back when the mod is switched off. This example also needs `Combat` in its `Uses=` line.

**3. Write `build.bat`.** Copy the one of Weather. The call to `link_check.bat` comes first.

**4. Update the generated lists and check:**

```
py -I tools/gen_mods.py --write
py -I tools/arch/arch.py check
```

**5. Commit** the folder and what `gen_mods.py` changed. No list in Core, Engine Fix or Mod Forge is edited by hand; a test proves that with a made-up mod.

Rules that save you a refused commit:

- Do no work in `DllMain`. Start in `Nioh3Mod_Init` or on a thread of your own.
- Check every service for NULL. Your mod has to run when the tool or the other mod is not there.
- Claim a place with `hook_claim` before you patch it. If somebody owns it, use their service.
- Never a log line per frame.
- No game files, no dumps and no extracted text in the repository: [PUBLIC_EXCLUSIONS.md](../../PUBLIC_EXCLUSIONS.md).

## Where to read on

| Page | For |
|---|---|
| [CONTRIBUTING.md](../../CONTRIBUTING.md) | How to send a change |
| [Engineer onboarding](../engineer/README.md) | The list of all developer pages |
| [README-tools.md](../../tools/README-tools.md) | The full rules for tools, services and mods |
| [Nioh 3 performance guide](../NIOH_3_PERFORMANCE.md) | Settings, and what limits the frame rate |
| [PERFORMANCE_CHANGES.md](../PERFORMANCE_CHANGES.md) | Every performance change, on or off |

Some older developer pages still speak of "four ASI mods". That is the structure of November; this page is the newer one.
