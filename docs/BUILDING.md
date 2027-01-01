# Building and testing the mods (fast)

How to build each module, rebuild only what you changed, run the tests that matter, and fix a build that will not go
through. Everything here comes from the build scripts in this repo. When a script and this page disagree, the script
is right; please open an issue so this page gets fixed.

Related: [CONTRIBUTING.md](../CONTRIBUTING.md) covers the decompiling workflow and pull requests.
[docs/engineer/SETUP.md](engineer/SETUP.md) has background on mod layout, ini files and logs; this page replaces its
toolchain and build sections. [docs/engineer/TESTS.md](engineer/TESTS.md) maps the test system.
[PUBLIC_EXCLUSIONS.md](../PUBLIC_EXCLUSIONS.md) lists what must never be committed.

## 1. One-time setup

Builds run on **Windows 10/11 x64**. Linux and Proton are runtime targets, and only the Mod Forge and updater Python
tests run there (section 7).

| Tool | Needed for | Install |
|---|---|---|
| MSVC x64 tools (`cl`, `link`, `ml64`) + Windows 10/11 SDK (`rc`, headers, libs) | the loader, EngineFix, CamKiProbe, the four `Performance\` DLLs, most C++ test harnesses | Visual Studio or Build Tools 2019 16.7 or newer, workload "Desktop development with C++" (component `VC.Tools.x86.x64`) plus a Windows SDK. Releases are built with MSVC 14.51 and SDK 10.0.26100. |
| Python 3.10+ with the **`py` launcher** | every build script (generators, checks, tests, the incremental wrapper) | python.org installer or the Python install manager. The scripts call `py`, not `python`. |
| zig through pip | Training and the 14 C `Mods\` modules | `py -m pip install --user ziglang`. The version is not pinned; releases are built with 0.16.0 (`py -m pip install --user ziglang==0.16.0` to match). Check with `py -m ziglang version`. |
| .NET Framework 4.x `csc.exe` | Mod Forge (`launcher/shrine`) | Already part of Windows 10/11 (`%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe`). No .NET SDK is needed. |
| `capstone` (optional, recommended) | the disassembly half of the any-build pattern tests | `py -m pip install capstone`, **without `--user`**: the tests run with `py -I`, which does not see user packages. If pip says "Defaulting to user installation", run it from an administrator terminal. Without it that half is skipped with a message, not failed. |
| `numpy` + `capstone` (optional) | adding new entries to an `rvas.json` (`tools/gen_rvas.py DUMP`) | `py -m pip install numpy capstone` (no `--user`, as above) |

### The MSVC shim: `tools\msvc\setup_x64.bat`

Every MSVC build script looks for this file. It is **machine-local and not in the repo**: each contributor makes their
own. You need it, because the script lookup order differs per module:

| Script | Looks for MSVC in this order |
|---|---|
| `mod\Nioh3EngineFix` | `cl` on PATH, then the shim, then Visual Studio through `vswhere` |
| `mod\Nioh3CamKiProbe`, `mod\n3engine` | `cl` on PATH, then the shim. No `vswhere`. |
| `mod\diagnostics`, `mod\framepacing`, `mod\streaming`, `mod\fpsshader` | **only the shim**. They call it unconditionally and stop if it is missing, even when `cl` is already on PATH. |
| `mod\*\tests\run_*.py` harnesses | the shim when it exists; otherwise they expect `cl` on PATH |

The shim must put `cl`, `link`, `ml64` and `rc` on `PATH`, set `INCLUDE` and `LIB`, and end with exit code 0. Create
`tools\msvc\setup_x64.bat` in your checkout. For a normal Visual Studio / Build Tools install:

```bat
@echo off
rem tools\msvc\setup_x64.bat - machine-local MSVC x64 environment for the mod build scripts (not committed)
where cl >nul 2>nul && where rc >nul 2>nul && exit /b 0
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%i\VC\Auxiliary\Build\vcvars64.bat" >nul
where cl >nul 2>nul || (echo setup_x64: no MSVC x64 tools found & exit /b 1)
exit /b 0
```

For a portable or unregistered MSVC, set the paths yourself (adjust the three values):

```bat
@echo off
set "MV=C:\path\to\VC\Tools\MSVC\14.51.36231"
set "SK=C:\Program Files (x86)\Windows Kits\10"
set "SV=10.0.26100.0"
set "PATH=%MV%\bin\Hostx64\x64;%SK%\bin\%SV%\x64;%PATH%"
set "INCLUDE=%MV%\include;%SK%\Include\%SV%\ucrt;%SK%\Include\%SV%\um;%SK%\Include\%SV%\shared"
set "LIB=%MV%\lib\x64;%SK%\Lib\%SV%\ucrt\x64;%SK%\Lib\%SV%\um\x64"
exit /b 0
```

Rules for the shim:

- Make it a **real file** in each checkout or worktree. Copy it into every new `git worktree`. Do not make it a
  junction or symlink: deleting a worktree can then delete the target.
- `tools\msvc\` is in `.gitignore`. Never force-add it: the paths in it are specific to your machine.
- Keep one shim per machine. The incremental wrapper records `INCLUDE`, `LIB` and the `cl.exe` path. If a VS prompt
  gives a different environment from the shim, switching between them rebuilds everything (section 4).

### Where to run the scripts

Run the scripts from **PowerShell or cmd**, using the script's full or relative path. Each script `cd`s to its own
folder first. From Git Bash, `cmd //c build.bat` does not work; use `powershell -File` or open a cmd window.

```powershell
$env:QG_BUILD_NOWAIT = '1'            # see the env var table in section 4
& .\mod\Nioh3EngineFix\build.bat
```

## 2. The architecture in short

- **22 independent modules**, one `build.bat` each under `mod\<module>\`. Each one builds a single DLL, and nothing
  builds "everything" for you. Its first line checks the mod's links: one that nobody declared stops the build
  (`docs/engineer/ARCH-TOOL.md`; needs Python). The loader `Nioh3Engine.asi` (`mod\n3engine`) loads the module DLLs from the game's
  `Performance\` and `Mods\` folders (table below).
- **MSVC C++ modules**: the loader + `Common\Core.dll`, EngineFix, CamKiProbe, and the four `Performance\`
  DLLs that were split out of EngineFix (Diagnostics, FramePacing, Streaming, FpsShaders). **zig modules**: Training
  and most of the small `Mods\` DLLs. The table below names the toolchain of each one.
- **Shared code** lives in `mod\common\` (C helpers for the zig modules: `gamerva.h`, `game_read*.h`, `mod_base.h`, ...),
  `mod\shared\` (ABIs, `hookchain.h`, `gamerva_impl.h`, `pattern_skip.h`, the build helper `clinc.py`) and feature
  folders (`mod\perf`, `mod\loading`, `mod\overlay`, `mod\input`, `mod\crash_guards`, `mod\fps120`, `mod\training`,
  `mod\bossrush\one`, `mod\camki`, ...). A module compiles files from several of these folders.
- **What forces a multi-module rebuild:** a change to a shared header, to a feature `.cpp` that two DLLs compile, or to
  Training's `rvas.json` (it generates `mod\common\rvas_gen.h`, which every zig module that includes `common\gamerva.h`
  picks up). Section 3 has the full list.
- **Feature dependency gate:** in EngineFix, a `mod\<feature>\*.cpp` may include only its own folder,
  `mod\common`, `mod\shared`, and the edges listed in `mod\shared\feature_deps.json`. A new cross-feature `#include`
  fails the compile with `error: feature dependency: ...`. If the edge is intended, rebuild once with
  `NIOH3_DEPCHECK_RECORD=1` to add it to the JSON. Otherwise, move the shared part into `mod\shared`.

<!-- generated by release/gen_modules.py: begin -->

| Module | Build | Toolchain of the DLL | Output in the module's folder | Installed in the game folder as |
|---|---|---|---|---|
| Loader + Core | `mod\n3engine\build.bat` | MSVC | `bin\Nioh3Engine.asi`, `bin\Common\Core.dll` | `Nioh3Engine.asi`, `Common\Core.dll` |
| ColorFilters | `mod\colorfilters\build.bat` | MSVC | `build\Nioh3ColorFilters.dll` | `Mods\ColorFilters\Nioh3ColorFilters.dll` |
| Weather | `mod\weather\build.bat` | zig | `build\Nioh3Weather.dll` | `Mods\Weather\Nioh3Weather.dll` |
| Diagnostics | `mod\diagnostics\build.bat` | MSVC | `build\Nioh3Diagnostics.dll` | `Performance\Diagnostics\Nioh3Diagnostics.dll` |
| FramePacing | `mod\framepacing\build.bat` | MSVC | `build\Nioh3FramePacing.dll` | `Performance\FramePacing\Nioh3FramePacing.dll` |
| Streaming | `mod\streaming\build.bat` | MSVC | `build\Nioh3Streaming.dll` | `Performance\Streaming\Nioh3Streaming.dll` |
| FpsShaders | `mod\fpsshader\build.bat` | MSVC | `build\Nioh3FpsShaders.dll` | `Performance\FpsShaders\Nioh3FpsShaders.dll` |
| EngineFix | `mod\Nioh3EngineFix\build.bat` | MSVC | `bin\Nioh3EngineFix.asi` | `Performance\EngineFix\Nioh3EngineFix.dll` |
| SkipLoadPrompt | `mod\skiploadprompt\build.bat` | MSVC | `build\Nioh3SkipLoadPrompt.dll` | `Mods\SkipLoadPrompt\Nioh3SkipLoadPrompt.dll` |
| SoulCores | `mod\soulcores\build.bat` | zig | `build\Nioh3SoulCores.dll` | `Mods\SoulCores\Nioh3SoulCores.dll` |
| BossRush | `mod\bossrush\build.bat` | zig | `build\Nioh3BossRush.dll` | `Mods\BossRush\Nioh3BossRush.dll` |
| BossInsert | `mod\bossinsert\build.bat` | zig | `build\Nioh3BossInsert.dll` | `Mods\BossInsert\Nioh3BossInsert.dll` |
| StyleMeter | `mod\stylemeter\build.bat` | zig | `build\Nioh3StyleMeter.dll` | `Mods\StyleMeter\Nioh3StyleMeter.dll` |
| FrameMeter | `mod\framemeter\build.bat` | zig | `build\Nioh3FrameMeter.dll` | `Mods\FrameMeter\Nioh3FrameMeter.dll` |
| DpsMeter | `mod\dpsmeter\build.bat` | zig | `build\Nioh3DpsMeter.dll` | `Mods\DpsMeter\Nioh3DpsMeter.dll` |
| AttackNames | `mod\attacknames\build.bat` | zig | `build\Nioh3AttackNames.dll` | `Mods\AttackNames\Nioh3AttackNames.dll` |
| ComboTrials | `mod\combotrials\build.bat` | zig | `build\Nioh3ComboTrials.dll` | `Mods\ComboTrials\Nioh3ComboTrials.dll` |
| CombatFlow | `mod\combatflow\build.bat` | zig | `build\Nioh3CombatFlow.dll` | `Mods\CombatFlow\Nioh3CombatFlow.dll` |
| ArtsProficiency | `mod\artsproficiency\build.bat` | zig | `build\Nioh3ArtsProficiency.dll` | `Mods\ArtsProficiency\Nioh3ArtsProficiency.dll` |
| CombatColors | `mod\combatcolors\build.bat` | zig | `build\Nioh3CombatColors.dll` | `Mods\CombatColors\Nioh3CombatColors.dll` |
| HeavierMovement | `mod\heaviermove\build.bat` | zig | `build\Nioh3HeavierMovement.dll` | `Mods\HeavierMovement\Nioh3HeavierMovement.dll` |
| Training | `mod\Nioh3Training\build.bat` | zig | `Nioh3Training.asi` | `Mods\Training\Nioh3Training.dll` |
| CamKi | `mod\Nioh3CamKiProbe\build.bat` | MSVC | `bin\Mods\CamKi\Nioh3CamKiProbe.dll` | `Mods\CamKi\Nioh3CamKiProbe.dll` |
| Jumpscare | `mod\jumpscare\build.bat` | zig | `build\Nioh3Jumpscare.dll` | `Mods\Jumpscare\Nioh3Jumpscare.dll` |
| Carnage | `mod\carnage\build.bat` | zig | `build\Nioh3Carnage.dll` | `Mods\Carnage\Nioh3Carnage.dll` |
| Audio | `mod\audio\build.bat` | MSVC | `build\Nioh3Audio.dll` | `Mods\Audio\Nioh3Audio.dll` |
| Outfits | `mod\outfits\build.bat` | MSVC | `build\Nioh3Outfits.dll` | `Mods\Outfits\Nioh3Outfits.dll` |
| Saves | `mod\saves\build.bat` | MSVC | `build\Nioh3Saves.dll` | `Mods\Saves\Nioh3Saves.dll` |
| ModCombos | `mod\modcombos\build.bat` | zig | `build\Nioh3ModCombos.dll` | `Mods\ModCombos\Nioh3ModCombos.dll` |
| Bosses | `mod\tools\bosses\build.bat` | zig | `build\Nioh3Bosses.dll` | `Mods\Tools\Bosses\Nioh3Bosses.dll` |
| Combat | `mod\tools\combat\build.bat` | zig | `build\Nioh3Combat.dll` | `Mods\Tools\Combat\Nioh3Combat.dll` |
| Frames | `mod\tools\frames\build.bat` | zig | `build\Nioh3Frames.dll` | `Mods\Tools\Frames\Nioh3Frames.dll` |
| GameState | `mod\tools\gamestate\build.bat` | zig | `build\Nioh3GameState.dll` | `Mods\Tools\GameState\Nioh3GameState.dll` |
| Input | `mod\tools\input\build.bat` | zig | `build\Nioh3Input.dll` | `Mods\Tools\Input\Nioh3Input.dll` |
| Ktgl | `mod\tools\ktgl\build.bat` | MSVC | `build\Nioh3Ktgl.dll` | `Mods\Tools\Ktgl\Nioh3Ktgl.dll` |
| Menu | `mod\tools\menu\build.bat` | MSVC | `build\Nioh3Menu.dll` | `Mods\Tools\Menu\Nioh3Menu.dll` |
| MenuUi | `mod\tools\menuui\build.bat` | MSVC | `build\Nioh3MenuUi.dll` | `Mods\Tools\MenuUi\Nioh3MenuUi.dll` |
| PlayerLog | `mod\playerlog\build.bat` | zig | `build\Nioh3PlayerLog.dll` | `Mods\Tools\PlayerLog\Nioh3PlayerLog.dll` |
| Present | `mod\tools\present\build.bat` | MSVC | `build\Nioh3Present.dll` | `Mods\Tools\Present\Nioh3Present.dll` |
| Probe | `mod\tools\probe\build.bat` | MSVC | `build\Nioh3Probe.dll` | `Mods\Tools\Probe\Nioh3Probe.dll` |
| Pso | `mod\tools\pso\build.bat` | MSVC | `build\Nioh3Pso.dll` | `Mods\Tools\Pso\Nioh3Pso.dll` |
| Reports | `mod\tools\reports\build.bat` | MSVC | `build\Nioh3Reports.dll` | `Mods\Tools\Reports\Nioh3Reports.dll` |
| TokoyamiWatch | `mod\tokoyamiwatch\build.bat` | zig | `build\Nioh3TokoyamiWatch.dll` | `Mods\Tools\TokoyamiWatch\Nioh3TokoyamiWatch.dll` |
| Trips | `mod\tools\trips\build.bat` | zig | `build\Nioh3Trips.dll` | `Mods\Tools\Trips\Nioh3Trips.dll` |

<!-- generated by release/gen_modules.py: end -->

Not in the table because it never ships: TestKit, the developers' tour and virtual pad (`mod\tools\testkit\build.bat`, MSVC; how to
build, install and use it: `tools/README-tools.md` section 6).

Each `build.bat` lists the real source files. Some `mod\Nioh3*\src\` folders still hold old copies of files that now
live in a feature folder. For example, Boss Rush also compiles `mod\bossrush\one\*.cpp`.
Read the build script before you edit a file.

## 3. Build only what you changed

Rebuild only the modules that compile the file you touched. To find them:

```powershell
git grep -l "psojournal.cpp" -- "mod/*/build.bat"     # which modules compile a .cpp/.c
git grep -l "hookchain.h" -- mod                       # who includes a header (then map the folder to a module below)
```

| You changed | Rebuild |
|---|---|
| `mod\Nioh3EngineFix\**` (incl. `patches.json`, `rvas.json`, `Nioh3EngineFix.ini`) | EngineFix |
| `mod\overlay`, `mod\tools\menu` | Menu (`mod\tools\menu\build.bat`) |
| `mod\perf`, `mod\loading`, `mod\input`, `mod\crash_guards`, `mod\fps120` | EngineFix, plus whichever of FramePacing, Streaming or Menu lists that file (`git grep` above). Examples: `perf\psojournal*.cpp` ships in EngineFix only; `fps120\aitimer120.cpp` and `perf\thrsched*.cpp` in FramePacing; `loading\zinflate.cpp` in Streaming. |
| `mod\shared\gamerva_impl.h` | EngineFix, CamKiProbe (its only includers; the other modules include `shared\gamerva.h`, a declaration) |
| other `mod\shared\*.h` | every module whose sources include it (`git grep`). The `*_abi.h` / `*_host.h` pairs usually connect EngineFix or Training with one sub-module. |
| `mod\bossrush\one\**`, `mod\bossrush\**` (`rvas.json`, `sites.json`, ini, tsv) | Boss Rush. Exception: `bossrush\one\sc_menu_host.h` is also compiled into SoulCores. |
| `mod\camki\**`, `mod\Nioh3CamKiProbe\**` | CamKiProbe |
| `mod\n3engine\**` | Loader + Core |
| `mod\Nioh3Training\src\**`, `mod\training\**` | Training, plus the zig mods that include that `training\` header (bossinsert, enemyai, stylemeter, dpsmeter, combatflow, artsproficiency, playerlog, tokoyamiwatch, soulcores, depending on the file) |
| `mod\Nioh3Training\rvas.json` (then `py -I mod\Nioh3Training\tools\gen_rvas.py`) or anything in `mod\common\` | Training and **every zig mod** that includes `common\` (all 14 except colorfilters, which includes only `common\colorgrade_calc.h` / `own_ini_calc.h`) |
| `mod\<x>\` of a zig mod (`weather`, `jumpscare`, ...) | that mod |
| `mod\common\colorgrade_calc.h` | ColorFilters (its tests) and EngineFix (dxbcpatch_test fixtures) |
| `launcher\shrine\**` | Mod Forge only: `powershell -NoProfile -ExecutionPolicy Bypass -File launcher\shrine\build.ps1` (seconds; output `launcher\shrine\out\Nioh3ModForge.exe`) |
| `launcher\shrine\linux\**` | nothing to build. Run the Linux tests (section 5). |
| `tools\updater\**` | nothing for the mods. Run the updater tests (section 5). |

After you edit an `rvas.json`, regenerate its header and commit both files. The EngineFix, BossRush and
CamKiProbe builds check them with `tools\gen_rvas.py --check`. EngineFix only warns and the other two fail. The Training
build does not check, so run Training's generator yourself:

```powershell
py -I mod\Nioh3EngineFix\tools\gen_rvas.py        # rvas.json -> src\rvas_gen.h
py -I mod\bossrush\tools\gen_rvas.py      # -> mod\bossrush\one\common\rvas_gen.h
py -I mod\Nioh3CamKiProbe\tools\gen_rvas.py       # -> mod\camki\rvas_gen.h
py -I mod\Nioh3Training\tools\gen_rvas.py         # -> mod\common\rvas_gen.h
```

EngineFix also regenerates `src\patches_gen.h` from `patches.json` on every build, and fails if the packaged menu
defaults or flip keys are stale. Fix those with `py -I mod\Nioh3EngineFix\tools\generate_menu_defaults.py` or
`py -I mod\Nioh3EngineFix\tools\generate_flip_keys.py`.

To try a build in the game, back up the game folder's files first. Then copy the output over the installed file named
in the section 2 table. Built `.asi` files are installed renamed to `.dll`.

## 4. Incremental builds and stamps

**Which modules are incremental.** Only **EngineFix** is. Its `cl` / `ml64` / `rc` / `link` steps
run through `mod\shared\clinc.py`. Every other module recompiles everything on each run; they are small. The Boss Rush
test programs are also compiled every time.

**How `clinc.py` decides.** Each step writes a stamp next to its first output: `<output>.inc.json`. Most stamps are in
`build\`, and the link stamp is next to the binary in `bin\`. A step reruns when any of these is true:

- the stamp is missing, or an output is missing or changed since the stamp;
- the argument list, `INCLUDE`, `LIB`, `CL`, `_CL_`, `LINK`, `_LINK_`, or the tool binary (path, size, mtime) changed;
- any recorded input differs in **size or mtime** (equality, not "newer than", so a `git checkout` that moves a file
  back in time still rebuilds). For `cl` the inputs are the source plus every header the compiler opened, recorded with
  `/sourceDependencies` (VS 2019 16.7+). For `ml64` they are `include` files; for `rc`, quoted files next to the `.rc`;
  for `link`, the `.obj/.res/.lib` inputs.

A failed step deletes its stamp. A file edited while its step runs leaves no stamp, so that step reruns next time.
`NIOH3_FULL_BUILD=1` ignores all stamps for one run. If `py` is not found, the wrapper is skipped and every step runs.
A skipped step leaves exactly the bytes a fresh run would have written.

Note: even on a no-change build, EngineFix still **runs** every test program and Python check in `build.bat`. Only
compiling and linking are skipped.

**The stale-stamp gotcha.** Stamps record **absolute paths**. Suppose you copy `build\` and `bin\` from another
checkout or worktree to skip a slow first build, and the original checkout still exists. Then every stamp compares
against the *other* checkout's sources, and those have not changed. Each step prints `up to date`, your `bin\` keeps
the copied binary, and `build.bat` exits 0. The binary then has old code and the old version string. Delete the stamps
in that case:

```powershell
Get-ChildItem mod\Nioh3EngineFix -Recurse -Filter *.inc.json | Remove-Item
```

Delete the stamps (or set `NIOH3_FULL_BUILD=1` once) when:

- you copied `build\` / `bin\` from anywhere else;
- a build says `up to date` but the binary does not have your change. Check the file time of `bin\*.asi`, or search
  the binary for `MOD_VERSION` from `src\dllmain.cpp`;
- you are making a binary for a release (a full rebuild costs only a few minutes).

You do **not** need to delete them after a `git checkout`, a branch switch or a toolchain update. Those are detected.

**Environment variables**

| Variable | Read by | Effect |
|---|---|---|
| `NIOH3_FULL_BUILD=1` | `mod\shared\clinc.py` | rerun every incremental step (ignore stamps) |
| `NIOH3_DEPCHECK_RECORD=1` | `clinc.py` feature gate | record a new cross-feature include in `feature_deps.json` instead of failing |
| `QG_BUILD_NOWAIT=1` | EngineFix, CamKiProbe and Training `build.bat`; the four `Performance\` scripts set it themselves | skips an optional wait at the start of the build. The scripts wait only if a maintainer-side measuring helper exists at `%UO_ROOT%\tools\harness\quiet.py` (default `%USERPROFILE%\universal-optimizer`) while an fps measurement holds its lock. Contributors do not have that helper, so for them it is a no-op; set it to `1` anyway, as CI does. |
| `ZIG_GLOBAL_CACHE_DIR`, `ZIG_LOCAL_CACHE_DIR` | zig itself; the build scripts do not set them | where zig keeps compiled objects and its MinGW libc build. The default global cache is `%LOCALAPPDATA%\zig`. If that cache is broken or slow, point both at a folder on a fast local SSD. |
| `NIOH3_HUD_DUMP`, `NIOH3_PTCL_DUMPS` | EngineFix `build.bat` tests | optional decrypted dumps for the HUD pattern and particle kernel tests (`;` separated for the latter) |

zig cache tips:

```powershell
$env:ZIG_GLOBAL_CACHE_DIR = 'X:\zig-cache'     # a fast local drive; keep it between builds
$env:ZIG_LOCAL_CACHE_DIR  = 'X:\zig-cache'
```

- The first zig build with an empty cache also builds zig's Windows libc, which is the slow part. Later builds reuse
  the cache. Keep the folder and do not delete it after each build.
- A zig cache hit does **not** print warnings again. To see every warning for a file, build once with a fresh, empty
  cache folder. The `split_proof_*.py` tests do exactly that.

## 5. Running tests fast

**Each module's `build.bat` is also its test gate.** It compiles and runs that module's unit tests and pattern checks,
and stops at the first failure. Building a module therefore tests it. No switch skips the tests.

| Suite | Command | Notes |
|---|---|---|
| one module | `& .\mod\<module>\build.bat` | builds and runs its gate tests |
| one EngineFix / BossRush / Training harness | `py -I mod\Nioh3EngineFix\tests\run_<name>.py` | about 100 `run_*.py` harnesses, most **not** run by `build.bat`. Run the ones next to the code you changed. They call `tools\msvc\setup_x64.bat` when it exists. A few expect `cl` on PATH; run those as `cmd /c "call tools\msvc\setup_x64.bat && py -I mod\Nioh3EngineFix\tests\run_crashupload_test.py"`. |
| Training C tests not in `build.bat` | `py -m ziglang cc -target x86_64-windows-gnu mod/Nioh3Training/tests/rush_speed_test.c -o mod/Nioh3Training/build/rush_speed_test.exe` (same for `rush_flow_test.c`), then run the exe | Boss Rush tests that `build.bat` does not build |
| Mod Forge selftest | `powershell -NoProfile -ExecutionPolicy Bypass -File launcher\shrine\build.ps1 -Verify` | builds, then runs `Nioh3ModForge.exe --selftest` (a window opens briefly) and checks that it left the game files in the default Steam folder unchanged. It writes `launcher\shrine\proof\*.png` and `selftest.log`; those are ignored, never commit them. |
| Mod Forge Linux (any OS with Python 3) | `cd launcher\shrine\linux; py -m unittest -v test_shrine` (on Linux: `python3 -m unittest -v test_shrine`) | run **without** `-I`: the tests import modules from the current folder. A few tests skip on Windows. `python3 shrine_tk.py --selftest` prints `SELFTEST OK`. |
| updater | `py -m unittest discover -s tools/updater -v` | without `-I`. `py tools/updater/test_exe_e2e.py` tests the frozen exe once it is built. |
| settings catalog | `py -I mod\settings\test_catalog.py` | needs git history |
| release guards | `py -m unittest discover -s release/tests -v`, `py -I release/test_publish_github.py` | |

**Full suite.** The repo has no single "run everything" script. Run every module gate in one go like this:

```powershell
$env:QG_BUILD_NOWAIT = '1'
Get-ChildItem mod\*\build.bat | ForEach-Object {
    & $_.FullName > "$($_.Directory.FullName)\build-all.log" 2>&1
    if ($LASTEXITCODE) { Write-Host "FAIL $($_.Directory.Name)"; Get-Content "$($_.Directory.FullName)\build-all.log" -Tail 30 }
    else { Write-Host "ok   $($_.Directory.Name)" }
}
```

Then run the Mod Forge selftest, the Linux and updater tests, and the `run_*.py` harnesses for the areas you touched.
Measured on one PC from a clean v2.0.26 tree: EngineFix about 12 minutes cold, and a no-change EngineFix build still
took about 13 minutes. Its gate tests dominate, especially the dump pattern tests when dumps are present. BossRush
took about 1.5 minutes, Training 4, the loader about 1, FramePacing under 1, and a small zig mod about 1.5 (empty zig
cache). So for a quick edit-compile loop on EngineFix, run the single `run_*.py` or test for your area while you work,
and run the full `build.bat` gate before you push. EngineFix also packages files from `tools\saves\` and
`re\scripts_re\`, so build from a full checkout.

**Parallelism.** Nothing in the repo runs builds or tests in parallel. Inside a module, steps run one after another and
`cl` is not given `/MP`. Modules write only to their own `build\` and `bin\` folders, and zig locks its own cache, so
you can run two *different* modules' `build.bat` in two terminals. Do not run a module's test programs by hand while
that same module is building: the build then fails to overwrite the running exe (`LNK1104`).

**Known failures to ignore.** These were failing before v2.0.26 and are not caused by your change. Treat any other
failure as real.

- `mod\Nioh3EngineFix\tests\run_menu_defaults_test.py`: GpuOpt `Barriers` default.
- `mod\Nioh3EngineFix\tests\run_menu_harness.py`: an assertion at `menu_harness` line 352.
- `mod\Nioh3EngineFix\tests\run_updatecheck.py`: manifest version. It reads the repo's stale `site/version.json`; the
  live file comes from the website.
- `mod\settings\test_catalog.py`: a "changed shipped default" report for `XPRTMode`.
- `release\tests\test_mod_forge_ship.py`: 1 failure + 1 error (`py -m unittest discover -s release/tests` otherwise
  passes).
- `release\check_release.py` reports maintainer-only tools that are missing from the public tree.

## 6. The any-build rule

Players run more than one game version. Supported today: Steam **3.00.02** and **3.00.01** (DLC 2), plus the older
**v2.02** that `symbols.tsv` and every `rvas.json` RVA are written against. Rules for every mod in this repo:

- **Every game address is found by byte pattern.** Never use `base + 0x1234567` directly. Code goes through `Grva(rva)`
  (EngineFix, CamKiProbe, and Training plus the zig mods via `mod\common\gamerva.h`) or `Site("name")`
  (Boss Rush `sites.json`). On v2.02 `Grva` returns the RVA unchanged. On any other build it scans for the entry's
  pattern from `rvas.json` and returns the address on that build, or 0 if the pattern is missing or not unique.
- **A pattern must match exactly once** in the executable sections of every supported dump. Its `??` wildcards may only
  cover displacements and relative branch targets, and a match must start on an instruction boundary.
- **No build gates.** Do not write "if version == X then enable". A feature whose pattern is not found turns itself off
  and writes one "skipped" line (`mod\shared\pattern_skip.h`); the report shows those lines. `known_build.h` exists for
  labels and the zero-cost v2.02 path, not to switch features on and off.
- `py -I tools\check_fixed_rvas.py` lists any raw `base + RVA` left in the sources. The build scripts run it and warn.

How the tests enforce it. These checks run inside the `build.bat` files:

| Test | Module | Checks |
|---|---|---|
| `mod\Nioh3EngineFix\tests\test_anybuild_sites.py`, `test_anybuild_boot_patterns.py`, `test_anybuild_menu_sites.py`, `test_anybuild_r292.py`, `test_r330_relocation.py`, `psojournal_gate_test.cpp`, and others | EngineFix | every patch site, boot pattern, menu site and reported feature resolves uniquely on 3.00.02 and 3.00.01 |
| `tools\anybuild_patterns.py --name BossRematch ...` / `--name CamKiProbe ...` | Boss Rush (One boss), CamKiProbe | every `rvas.json` / `sites_gen.h` pattern is unique on both dumps; wildcards checked by disassembly; v2.02 report-only |
| `mod\Nioh3Training\tests\test_anybuild_patterns.py`, `rushki_patterns_test.py`, `rush_reallevel_patterns_test.py`, `grfn_test.c` | Training (also run by Jumpscare) | the same for Training's `rvas.json`; `GrFn` never calls `base + 0` |

**These tests need decrypted dumps, and without them they skip and exit 0.** A skip is not a pass. To make a dump of
your own install, run `py -I tools\progress\dump_nioh3.py` at the title screen with mods off (see
[CONTRIBUTING.md](../CONTRIBUTING.md)). Then pass it explicitly:

```powershell
py -I mod\Nioh3EngineFix\tests\test_anybuild_sites.py  <3.00.02 dump> <3.00.01 dump> [<v2.02 dump>]
py -I mod\Nioh3Training\tests\test_anybuild_patterns.py <3.00.02 dump> <3.00.01 dump>
& .\mod\jumpscare\build.bat <root>   # expects <root>\exe-dlc2-30002\Nioh3.dump.exe and <root>\exe-dlc2-day1\Nioh3.dump.exe
```

Most dump tests take the dumps as arguments in that order. When run with no arguments (as `build.bat` does), they look
in fixed default paths written at the top of each script. `tools\anybuild_patterns.py` only reads those defaults. If you
have just one game version, you can pass the same dump in both positions. That checks your build only, so say so in
the pull request; the maintainer runs the two-dump check before a release. Never commit or share a dump.

## 7. Troubleshooting

**"My compiler can't build EngineFix"**

| Symptom | Cause | Fix |
|---|---|---|
| `ERROR: no MSVC toolchain found` | no `cl` on PATH, no shim, no Visual Studio found by `vswhere` | install the C++ x64 tools (section 1) or create the shim |
| `'ml64' is not recognized` / `clinc: ml64 not on PATH` | x86-only or ARM tools on PATH | use the **x64** environment (`vcvars64.bat`, `bin\Hostx64\x64`) |
| `clinc: rc not on PATH`, `cannot open include file 'windows.h'`, `LNK1104: cannot open file 'kernel32.lib'` | Windows SDK missing or not on `INCLUDE` / `LIB` | install a Windows 10/11 SDK; with a portable shim, check `SK` / `SV` |
| EngineFix builds with zig / clang / MinGW and fails | EngineFix, CamKiProbe, the loader and the `Performance\` DLLs are **MSVC only** (MASM `.asm`, `/MERGE`, MSVC flags) | use MSVC; only Training and the 14 zig mods use zig |
| `D9002 ignoring unknown option '/sourceDependencies...'` and header edits are not picked up | MSVC older than VS 2019 16.7 | update the build tools, or build with `NIOH3_FULL_BUILD=1` every time |
| `'py' is not recognized`, or `build_package.py` fails at the end | no Python launcher; EngineFix packages its save helpers with `py` | install Python with the `py` launcher |
| `ERROR: gen_header.py failed` / `packaged menu defaults stale` / `flip keys differ` | a generated file is out of date after your edit | run the generator named in the message (section 3) and commit its output |
| `error: feature dependency: ... includes ...` | new cross-feature `#include` | move the code to `mod\shared`, or record the edge (section 2) |
| `LNK1104` on a `build\*_test.exe` or on `bin\*.asi` | the file is in use (a test you started, or a debugger) | close it and rebuild |
| `exit 11 ... measuring lock` | the maintainer-side quiet gate | set `QG_BUILD_NOWAIT=1` |
| `cmd //c build.bat` from Git Bash does nothing useful | Git Bash argument handling | run from PowerShell or cmd |
| build passes but the new code is not in the binary | stale stamps (section 4) | delete `*.inc.json` in that module |

**zig modules.** `No module named ziglang` means `py -m pip install --user ziglang`. If you get odd cache errors or
access-denied errors under `%LOCALAPPDATA%\zig`, point `ZIG_GLOBAL_CACHE_DIR` and `ZIG_LOCAL_CACHE_DIR` at a new folder.
If you see warnings or errors that the release build does not show, compare `py -m ziglang version` with 0.16.0.

**Mod Forge.** `csc.exe missing` means .NET Framework 4.x is not installed (it ships with Windows 10/11).
`error CS1566 ... proof\icon-preview.png` means your checkout is from v2.0.21 to v2.0.26, where that build input was
missing. It is tracked again from the commit that added this page; pull, or take it from tag v2.0.20:
`git show v2.0.20:launcher/shrine/proof/icon-preview.png > launcher\shrine\proof\icon-preview.png`. In PowerShell 5.1,
`>` writes text, not bytes, so run that line from cmd or Git Bash.

**Linux.** You can't build the mod DLLs on Linux with these scripts; they are Windows `.bat` files. The Mod Forge
that ships (`launcher/forge-app`) builds on both systems; CI builds and tests it on Linux
(`.github/workflows/linux-forge-native.yml`). The old Linux Mod Forge (`launcher/shrine/linux`) is plain Python and no
longer built by CI. For its tests, use `python3 -m unittest -v
test_shrine` from that folder and `python3 -m unittest discover -s tools/updater -v` from the repo root.
`sh tools/updater/test_linux_launcher.sh` checks the Linux launcher with a fake Wine.

## 8. Releases (single-mod or multi-mod)

Single-mod updates ship without rebuilding unrelated DLLs:

1. Edit only the changed mod (`mod/<X>/...`). Do **not** bump `#define MOD_VERSION` in `mod/Nioh3EngineFix/src/dllmain.cpp` or regenerate `mod/overlay/patchnotes_gen.h`: EngineFix, Menu and Reports read `manifest.ini` `Version=` at runtime, and Menu reads `mod/tools/menu/patchnotes.dat` at runtime.
2. Once after each public release, before the next one: put that release's defaults into the history. Its updater files are on `files-vX.Y.Z`: save `Nioh3Training.ini` as `DIR/vX.Y.Z/Nioh3Training.ini` and `Nioh3BossRush.ini` as `DIR/vX.Y.Z/Nioh3BossRematch.ini`, then run `py -I tools/gen_ini_defaults.py --collect DIR` and `py -I tools/gen_ini_defaults.py`. If no default changed, both mods' tables stay as they are and neither is rebuilt.
3. Write `release/notes-vX.Y.Z.md` and run `py -I tools/fastrel/bump_release.py --version X.Y.Z --notes release/notes-vX.Y.Z.md` (updates `release/VERSION`, the 3 runtime `manifest.ini` `Version=` lines, `release/patch_notes.json`, and `mod/tools/menu/patchnotes.dat` — zero C++ files touched).
4. Run `py -I tools/fastrel/release.py --version X.Y.Z --prev-version PREV --sitelive <SITE_DIR> --news "X.Y.Z: ..." --split-files --reuse-forge` (add `--publish --deploy-site` to go live, `--timings FILE` for the time of each stage). It builds **only the changed mod(s)**, runs their tests + combo/partner mix cases, incrementally rewrites only changed members into the zips (raw-copying all unchanged DLLs byte-for-byte), checks `publish_github.py` against `release/VERSION` on public `main`, and runs `tools/fastrel/smoke.py`.
5. Commit `release/released_sources.json`: after publishing, `release.py` writes into it which commit the release was made from. The public repo has one commit per release, which a working history does not have, so the next release is compared with the commit in this file. Without an entry the tool stops and says so.

**Mod Forge in such a release.** Mod Forge does *not* read its version from a manifest: `ForgeAppVersion` is built into the program, and it compares only that number with the newest release whose page has `Nioh3ModForge.exe`. An unchanged Mod Forge on the page of a newer release is therefore offered, downloaded (70 MB) and offered again at every start.

- `launcher/` unchanged: `--reuse-forge`. Both programs stay the previous release's, byte for byte, and `release.py` publishes with `--without-forge`: `Nioh3ModForge.exe` and `Nioh3ModForge-Linux` are not on the player's page (the exe stays on `files-vX.Y.Z`, the updater's list names it). Mod Forge then finds no newer one and still offers the mods (`launcher/forge-core-tests/SmallUpdateTests.cs`). The release notes must not send players to "this page" for Mod Forge.
- `launcher/` changed: omit `--reuse-forge`, and build Mod Forge for this version first.
- `publish_github.py` refuses a program that is not of the release's version unless `--without-forge` is given, and refuses `--without-forge` with a program that is.
- Never link to `releases/latest/download/Nioh3ModForge.exe` or `.../Nioh3ModForge-Linux`: the newest release may not have them. `Nioh3-Setup.exe` and `Nioh3-Setup-Linux.pyz` are on every page.

If you help with a release:

- **Rebuild every shipped binary from source.** Don't hand-patch binaries (hex edits, edited resources, or copied
  version strings). The loader, the report and Mod Forge check PE build stamps, file hashes and version strings, so an
  edited or mismatched binary shows up as a broken or mixed install for players.
- **Only ship modules whose source changed.** Keep the previous release's files for the others.
- **If you can't build a module whose source did change**, perhaps because your toolchain fails on it, don't ship an old
  or edited binary in its place. Tell the maintainer which module and what error you got. A maintainer can build that
  module from the same commit, or the release can wait. If you can't build a module whose source did not change, you
  don't need to: reuse the previous release's file for it and mention that in the PR.
- Say in the PR which modules you rebuilt and which tests you ran, including any any-build tests that skipped for lack
  of dumps.
