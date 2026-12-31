# Proton / Wine review of the mod stack

Static review of commit `d51b70a87` (branch `feat/linux-fixes`, before `try/14` was merged). Line numbers are from that commit; `dllmain.cpp` has moved since.

- **In scope:** `mod/n3engine`, `mod/tools/*`, `mod/Nioh3EngineFix`, and the shared and feature code they compile.
- **Not in scope:** the separate mods (Frame Pacing, Diagnostics, Streaming, Saves, Training, Boss Rematch and so on). They are named only where they meet code in scope.
- **Nothing was run.** The game, Proton and Wine were not started. Every effect on the player below is a prediction.

How to read the evidence:

- **[checked]**: read in our source, or in the files of a locally installed Proton (9.0, 10.0, 11.0, Experimental, Hotfix, GE10-25, GE10-34).
- **[old log]**: seen in an existing log from Engine Fix 1.8.71 on Proton 11.0. That build is older than the Core + tools + mods split.
- **[memory]**: general knowledge about Wine or gamescope, not checked here.

Paths are relative to `mod/` unless they start with `docs/` or `launcher/`.

## Summary, worst first

No code was found that must break under Proton. The Wine checks listed under "Wine handling that is already there" are all still in place after the split.

1. **Possible hang at start (not only on Wine).** Engine Fix's own patch writer freezes all threads without the shared freeze lock. Two freezers can then stop each other for good. Rare, never seen.
2. **The report website and the saves folder are opened with Wine's `explorer.exe`.** The page or folder may not open, or a Wine window may cover the game. The report row says "Opened" either way.
3. **Nothing loads without the `dinput8` launch option.** The player gets no message in the game. It is documented, and the Linux launcher sets it.
4. **Start-up patching is slow.** The old log shows about 2.5 s for 49 patch groups.
5. **Cyrillic, Greek and symbol text in the new menu uses MS Gothic.** It should be readable but look odd. Emoji have no font.
6. **Two fallback windows may be hard to see or close under gamescope:** the "Present tool is missing" box and the plain fade window. Both appear only when a part of the install is missing or not ready.

## Findings

### 1. Engine Fix freezes threads without the shared lock

- **Where:**
  - `Nioh3EngineFix/src/dllmain.cpp:1542` (`FrozenAttempt`, suspends at `:1560`)
  - `Nioh3EngineFix/src/dllmain.cpp:1639` (`CensusAttempt`)
  - `crash_guards/devresetguard.cpp:250` (on by default)
  - `input/padmaplock.cpp:122` (on by default)
  - `perf/meshflags.cpp:116` (`C419 = 1`)
  - `perf/dsubcount.cpp:170` (off by default)
  - `Nioh3EngineFix/src/heartbeat.cpp:279` (one thread at a time)
- **What the code does:** it suspends every other thread, writes the patch, then resumes them. None of these places takes `codepatch::FreezeGuard`.
- **Why it matters:** `shared/codepatch.h:46-52` says whoever suspends threads must hold that lock. Without it, two freezers can suspend each other and nothing resumes them. `tools/pso/pso.cpp:383`, `perf/gpuopt.cpp:790` and the Frame Pacing mod do take it, but that does not help when the other side does not.
- **Why it can overlap:** Engine Fix patches on its own thread (`dllmain.cpp:4783`). The loader goes on to load the next mod meanwhile.
- **Wine difference:** thread suspension goes through wineserver, so each freeze probably lasts longer and the risky window is wider [memory].
- **Player sees:** in the worst case, the game hangs at start. Trying again would normally work.
- **Severity:** breaks, but rarely. **Confidence:** high that the lock is missing; low to medium that players hit it, because no case was found.
- **Possible fix:** take `FreezeGuard` around each freeze attempt in these files.

### 2. Web page and folder buttons use Wine's Explorer

- **Where:**
  - `crash_guards/crashreport.cpp:1067-1071` (`OpenReportUrl`), called at `tools/menu/menu/items.h`
  - `loading/savefiles.cpp:264` (`OpenFolder`), called at `tools/menu/menu/actions.h`
  - Both use `Nioh3EngineFix/src/shellopen.h:54-75`
- **What the code does:** it starts `explorer.exe` with the address or folder. It has no Wine check.
- **Wine difference:** the text strings in Proton 11's `explorer.exe` contain no web address handling. `winebrowser.exe` is the program that knows `http://` and `xdg-open` [checked, strings only]. What `explorer.exe` does with a web address was not established.
- **Already known in our code:** `updatecheck.cpp:133` says Wine's Explorer "can stay open indefinitely without reaching a Linux file manager". `items.h:268` says it "covers the game". The Update row and the report *folder* are handled for that reason (`updatecheck.cpp:171-181`, `items.h:269-270`). The report *website* and the saves folder are not.
- **Player sees:** no browser, or a Wine file window over the game. The row still says "Opened ..." (`items.h:272`, `:276`), because the result of `Open` is ignored. The address is also copied to the clipboard, so the player can still paste it.
- **Severity:** degraded. **Confidence:** high on the code, medium on the effect.
- **Possible fix:** on Wine, show the address or the Linux path in the game, as the Update row does.

### 3. The `dinput8` launch option is required

- **Where:** `README.md:79` (repo root), `docs/engineer/SETUP.md:109`, `Nioh3EngineFix/README.md:399-403`.
- **What happens:** the loader is a proxy named `dinput8.dll`. Without `WINEDLLOVERRIDES="dinput8=n,b" %command%`, Wine should use its own `dinput8` [memory]. None of our code then runs, so none of it can warn.
- **Player sees:** the plain game with no menu and no new log lines.
- **Help that exists:** `launcher/shrine/linux/shrine_launch.py` adds the option, and `shrine_report.py:505` names it as a likely cause.
- **Only this name is needed.** The stack ships no `dxgi` or `d3d12` proxy.
- **Severity:** breaks when the option is missing. **Confidence:** high on the requirement, medium on Wine's default.

### 4. Start-up patching is slow

- **Where:** `Nioh3EngineFix/src/dllmain.cpp:1700` (`ApplyBatch`). Each group gets at least one freeze of the whole process.
- **Evidence:** 49 groups took about 2.5 s, roughly 50 ms each [old log]. There is no Windows figure to compare with.
- **Player sees:** possibly stutter during the first seconds.
- **Severity:** cosmetic to degraded. **Confidence:** high on the time in that log, low that a player notices.

### 5. Menu fonts

- **Where:** `tools/menuui/mu_text.c:86-92` (font order), `:96-99` (Linux paths), `:195` (`Fallback`).
- **What is fine:** the menu carries its own font for Latin text, so a missing Segoe UI does no harm. Proton ships fonts for Japanese, Chinese and Korean [checked].
- **What differs:** the built-in font has no Cyrillic, Greek, arrows, stars or check marks. Of the listed fonts, Proton has none before `msgothic.ttc`. It therefore wins over Arial and Tahoma, which come later.
- **Player sees:** wide, uneven Cyrillic or Greek letters. Bold Chinese, Japanese and Korean mostly show as regular weight. Emoji show no proper glyph, because no font Proton ships that was tested has them.
- **Linux paths:** Steam's container has only DejaVu Sans at those paths, so the Noto CJK entries normally find nothing. This is harmless, because Proton's own fonts come first.
- **Severity:** cosmetic. **Confidence:** high on which font is picked, medium on how it looks.
- **Possible fix:** put `arial.ttf` and `tahoma.ttf` ahead of `msgothic.ttc` for characters outside CJK.

### 6. "Present tool is missing" message box

- **Where:** `overlay/osd.cpp:209-222`.
- **What the code does:** it shows a normal Windows message box on its own thread when `Nioh3Present.dll` is missing or too old. The game keeps running.
- **Wine difference:** under gamescope this is a second window. It may take focus, stay hidden, or ignore a gamepad [memory].
- **Player sees:** possibly a box that cannot be closed without a mouse or keyboard, or no box and no menu.
- **Severity:** degraded, only with a damaged install. **Confidence:** high on the code, low on the effect.

### 7. Plain fade window for trips

- **Where:** `tools/trips/trips_cover.h:160-166` (choice), `:118` and `:135` (the window).
- **What the code does:** it uses the Menu & Overlay tool's in-game overlay when that is there. Otherwise it puts a transparent topmost window over the game.
- **Wine difference:** gamescope may not blend that window over the game [memory].
- **Player sees:** no fade, or a black flash, during a boss trip. Only when the overlay service is missing at the time of the choice.
- **Severity:** cosmetic. **Confidence:** high on the code, low on the effect.

### 8. Smaller points

| Where | What differs | Player sees | Severity | Confidence |
|---|---|---|---|---|
| `input/hidpoll.cpp:296-300` | Proton 9.0 and 10.0 do not export `CM_Unregister_Notification`; 11.0, Experimental, Hotfix and both GE builds do [checked] | The game's stock 500 ms pad check stays. The gain from this option is lost | fine | high |
| `perf/cbvupload.cpp:501-515` | `SRT` reads vkd3d-proton's private handle layout. A new vkd3d-proton could change it; `perf/srt_driver_check.h` tests that first and switches SRT off | Nothing by default (`SRT = 0`). Wrong textures are possible if switched on | fine while off | medium |
| `Nioh3EngineFix/src/heartbeat.cpp:139-186` | Thread state and wait reason come from `NtQuerySystemInformation`. Wine may fill in placeholders [memory] | Nothing. Stall lines in the log may mislead whoever reads them | fine | low |
| Paths in logs, menu and reports | Proton can map the game library to `S:` [old log, and Proton's script]. Only the Update notice turns it into a Linux path (`updatecheck.cpp:149-162`) | Paths such as `S:\steamapps\...` | cosmetic | high |
| `n3engine/src/loader.cpp:192-201`, `common/engine_paths.h:88` | Folders outside the ANSI code page need a short 8.3 name. Wine makes these up itself [memory] | If it fails, a mod may not find its ini or log | degraded, rare | low |
| `Nioh3EngineFix/src/updatecheck.cpp:241` | The Mod Forge check at start is skipped on Wine | No automatic check from the game. This is on purpose | fine | high |
| `n3engine/src/loader.cpp:764-771` | The stale outfit-mask check needs `shrine-bodymask.fp`. Only the Windows launcher source (`BodyPartMasks.cs`) mentions that file | Without the file the check does nothing | fine | medium |

## Wine handling that is already there

These checks were found in the current source. Whether each one still helps needs a live test.

- **One shared check, many copies.** `Nioh3EngineFix/src/platform.h:9` looks for `wine_get_version` in `ntdll`. Several files repeat it instead of using it. All seven Proton builds export that function [checked].
- **Settings at -1 pick a value by system:** `dllmain.cpp:743-790`. Examples: `W3_TimeoutMs` at `:980`, `W6` at `:1011`, `GF` at `:1025`, `MQ` at `:1046`.
- **Message wait:** plain `Sleep` on Wine, `dllmain.cpp:4455`.
- **Frame generation:** the F1 limiter has its own Wine switch, `FGOnWine`, at `dllmain.cpp:2519`; the FGC guard is at `:2725`.
- **Overlay latency:** `overlay/osd.cpp:265-272`.
- **Off on Wine:** pipeline preload (`perf/psojournal.cpp`, told through `perf/pso_client.h:18`), upload heap changes (`perf/gpu_uploadheap.cpp:370`), P/E-core pinning (`perf/poolopt.cpp`), DRED (`crash_guards/devremoved.cpp:20-25`).
- **On only on Wine:** barrier rewrites R1, R2a and R2b (`perf/gpuopt.cpp:975`).
- **DirectInput:** Wine's A call goes through the W call, and only the outer one is used (`tools/menu/menu/hooks.h`).
- **Debug output:** `SkipDebugString = 1` avoids a costly call on Wine (`dllmain.cpp:549-552`).
- **vkd3d-proton owner check:** `common/listowner.h` accepts the `d3d12.dll` in the system folder.

## Checked and fine

"Fine" means nothing was found by reading. It does not mean tested.

- **Loader:** it loads mods on a worker thread, not inside `DllMain` (`n3engine/src/loader.cpp:1075`).
- **File watching:** no `ReadDirectoryChangesW` in scope. The ini files are polled.
- **Guard pages:** the code never sets them. Memory scans only check for them and skip them.
- **Exports:** the unusual system functions looked up by the code exist in all seven Proton builds, except the one in section 8. An export can still be a stub.
- **Hook targets:** the old log shows Present hooks on Streamline's table, `ExecuteCommandLists` in `d3d12core.dll`, and the XInput, DirectInput and keyboard hooks installing. It also shows the overlay's fallback queue working. All of that is from before the split.
- **Pso tool:** it allows for direct and compute lists sharing one table, and it takes the freeze lock.
- **NVAPI and AGS:** no calls found. Streamline is only recognised, not called.
- **Crash guards:** Motion, AI chain and Assert guards match exact addresses and otherwise pass the exception on (`crash_guards/motionguard.cpp:41`, `fps120/aichainguard.cpp:35`, `crash_guards/assertguard.cpp:70`). If Wine reported something else, a guard would simply not act.
- **Crash reports:** they name the Wine version and host kernel (`crash_guards/crashreport.cpp:345-360`).
- **Save library:** the default is the built-in code, not Python (`loading/savefiles.cpp:94`). It publishes with plain renames that do not replace a target (`loading/savelib.cpp:212`, `:291`, `:326`).
- **Steam keyboard:** if the Steam calls are missing or fail, the built-in key grid is used (`crash_guards/reportsend.cpp:886-900`, `:1102-1115`).
- **Missing MenuUi tool:** the menu falls back to the older text menu (`tools/menu/menu/look/look_draw.h`).
- **Boss Rush and pop-up text:** it asks for Georgia, which Proton ships [checked].
- **Tools `bosses`, `gamestate`, `ktgl`, `probe`:** a search for risky calls (thread suspension, exception handlers, page protection, processes, hooks, registry) found none.
- **Tools `combat` and `frames`:** they patch game code without freezing threads (`tools/combat/combat_decide.h:289-295`, `tools/frames/frames.c:71-79`). That is the same risk on Windows and not a Wine difference.

## Needs a live test under Proton

1. Start the full stack 20 times or more. Look for a hang at start (section 1).
2. Overlay and menu after the split, with frame generation off, FSR and DLSS where available.
3. Frame limiter accuracy (L1 and F1), with frame generation on and off.
4. The report row and "open saves folder". Does a browser or window appear? Does Steam still show the game as running after quitting?
5. Menu text in Russian, Greek, Japanese, Chinese and Korean, plus names with emoji.
6. Under gamescope: rename the Present tool and see whether the message box shows and can be closed with a pad.
7. Under gamescope: a boss trip with the fade, with and without Engine Fix.
8. Pad unplug and replug on Proton 10 and on Proton 11.
9. Crash tests: is the report written, and does the Assert guard continue past a breakpoint?
10. Game installed in a folder with a non-Latin name.
11. "Reverse Mods" while the game runs. It renames loaded files.
12. Save backup and import at the title screen.
13. Start without the launch option, to confirm the plain game starts.
