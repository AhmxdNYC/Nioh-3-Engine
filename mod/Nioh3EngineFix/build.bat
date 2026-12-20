@echo off
rem Build Nioh3EngineFix.asi (Release x64, /O2, static CRT /MT). Needs MSVC (cl, ml64, link) + Windows SDK.
rem Finds a toolchain in this order: already on PATH (Developer prompt / CI), the portable MSVC at
rem ..\..\tools\msvc\setup_x64.bat (this PC), or Visual Studio / Build Tools via vswhere.
setlocal
cd /d "%~dp0"
rem #162114 quiet gate: wait while a live fps measurement holds a measuring lock (uo quiet.py wait-lock; exit 11 after
rem QG_LOCK_WAIT_MIN, default 120). QG_BUILD_NOWAIT=1 skips it (CI); no uo checkout or no py = no wait.
if not defined UO_ROOT set "UO_ROOT=%USERPROFILE%\universal-optimizer"
if "%QG_BUILD_NOWAIT%"=="1" goto :qgdone
if not exist "%UO_ROOT%\tools\harness\quiet.py" goto :qgdone
where py >nul 2>nul || goto :qgdone
py -I "%UO_ROOT%\tools\harness\quiet.py" wait-lock
if errorlevel 11 (echo ERROR: an fps measurement still holds the measuring lock - build not started & exit /b 11)
:qgdone

where cl >nul 2>nul && goto :have
if exist "%~dp0..\..\tools\msvc\setup_x64.bat" (
    call "%~dp0..\..\tools\msvc\setup_x64.bat"
    goto :have
)
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
        call "%%i\VC\Auxiliary\Build\vcvars64.bat" >nul
    )
)
:have
where cl >nul 2>nul || (echo ERROR: no MSVC toolchain found & exit /b 1)
rem #187093 incremental build: every cl / ml64 / rc / link step runs through ..\shared\clinc.py, which reruns it only when an
rem output is missing or changed, or a source, #include, flag or the tool differs from its stamp (build\*.inc.json). A
rem skipped step keeps the bytes a fresh run writes (pecmp SAME CODE). NIOH3_FULL_BUILD=1 reruns every step. No py = plain run.
rem #187125 feature gate: a mod\<feature>\*.cpp may include only its own folder, mod\common and mod\shared, plus the edges
rem listed in ..\shared\feature_deps.json; a new cross-feature #include fails its compile (clinc.py feature_check).
set "INC="
rem   python.exe itself, not the py launcher: ~140 calls, the launcher alone doubles each one's start-up
for /f "usebackq delims=" %%p in (`py -I -S -c "import sys; print(sys.executable)" 2^>nul`) do set "INC="%%p" -I -S ..\shared\clinc.py"
set "NIOH3_DEPCHECK=%~dp0..\shared\feature_deps.json"

rem regenerate the patch table header from patches.json when Python is available (it is checked in anyway)
where py >nul 2>nul && py -I tools\gen_header.py
if errorlevel 1 (echo ERROR: gen_header.py failed & exit /b 1)
where py >nul 2>nul && py -I tools\generate_menu_defaults.py --check
if errorlevel 1 (echo ERROR: packaged menu defaults stale & exit /b 1)
where py >nul 2>nul && py -I tools\generate_flip_keys.py --check
if errorlevel 1 (echo ERROR: stale-ini flip keys differ from packaged-ini history - run tools\generate_flip_keys.py & exit /b 1)
rem fixed game RVAs: rvas.json -> src\rvas_gen.h must be current; warn about any raw base + RVA left (tools\check_fixed_rvas.py)
where py >nul 2>nul && py -I tools\gen_rvas.py --check
if errorlevel 1 echo WARNING: rvas.json / rvas_gen.h out of date - run tools\gen_rvas.py with a decrypted dump
if not exist build mkdir build
where py >nul 2>nul && py -I ..\..\tools\check_fixed_rvas.py > build\fixed_rvas.txt 2>&1
if errorlevel 1 echo WARNING: raw fixed game RVAs left - see build\fixed_rvas.txt

if not exist build mkdir build
if not exist bin mkdir bin

rem HUD lookup checks use the same scanner as runtime. CI can supply a decrypted image.
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\hud_patterns_test.exe /Fobuild\hud_patterns_test.obj tests\hud_patterns_test.cpp || exit /b 1
if defined NIOH3_HUD_DUMP (
    build\hud_patterns_test.exe "%NIOH3_HUD_DUMP%" || exit /b 1
) else (
    build\hud_patterns_test.exe || exit /b 1
)

rem 2.0.28 log tags: "[enginefix][level][area] " on every Log line (..\common\n3logtag.h), built as C++ here (C in Training)
%INC% cl /nologo /TP /EHsc /std:c++17 /W4 /Febuild\n3logtag_test.exe /Fobuild\n3logtag_test.obj ..\common\tests\n3logtag_test.c || exit /b 1
build\n3logtag_test.exe || exit /b 1
rem page sections (menu/sections_calc.h, shared/abi/sections_abi.h; audit #1): ids, cache, BUSY keeps rows, presses by key
%INC% cl /nologo /EHsc /std:c++17 /W4 /WX /Febuild\sections_test.exe /Fobuild\sections_test.obj tests\sections_test.cpp || exit /b 1
build\sections_test.exe || exit /b 1
rem Preset startup persistence and VRS independence (no game/device).
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\extraperf_menu_test.exe /Fobuild\extraperf_menu_test.obj tests\extraperf_menu_test.cpp || exit /b 1
build\extraperf_menu_test.exe || exit /b 1

rem B4 save discipline (audit M1): the in-game save and the catalog store write only keys changed in game (no game).
%INC% cl /nologo /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /Febuild\save_diff_test.exe /Fobuild\save_diff_test.obj tests\save_diff_test.cpp || exit /b 1
build\save_diff_test.exe || exit /b 1
%INC% cl /nologo /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /Febuild\settings_store_test.exe /Fobuild\settings_store_test.obj tests\settings_store_test.cpp || exit /b 1
build\settings_store_test.exe || exit /b 1

rem #194017 DXBC patch refusals (no game/GPU; regression #194439). The color filter's own checks run in mod\colorfilters\build.bat.
%INC% cl /nologo /Od /EHsc /std:c++17 /W4 /Febuild\dxbcpatch_test.exe /Fobuild\dxbcpatch_test.obj tests\dxbcpatch_test.cpp || exit /b 1
build\dxbcpatch_test.exe || exit /b 1
rem Particle visibility / size: GPU particle vertex-builder kernel patch, run on WARP (synthetic kernel always; the
rem game kernels from every exe dump in NIOH3_PTCL_DUMPS, ; separated - default the local RE dumps when present).
%INC% cl /nologo /Od /EHsc /std:c++17 /W4 /Febuild\particlepatch_test.exe /Fobuild\particlepatch_test.obj tests\particlepatch_test.cpp || exit /b 1
if not defined NIOH3_PTCL_DUMPS if exist "D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe" if exist "D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe" set "NIOH3_PTCL_DUMPS=D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe;D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe"
set "PTCL_ARGS="
if defined NIOH3_PTCL_DUMPS for %%d in ("%NIOH3_PTCL_DUMPS:;=" "%") do call set "PTCL_ARGS=%%PTCL_ARGS%% %%d"
build\particlepatch_test.exe %PTCL_ARGS% >build\particlepatch_test.txt || (type build\particlepatch_test.txt & exit /b 1)

rem Report/update/save links open via Explorer without SteamAppId (Steam 'Game already running' after quit; no game).
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\shellopen_test.exe /Fobuild\shellopen_test.obj tests\shellopen_test.cpp || exit /b 1
build\shellopen_test.exe || exit /b 1
rem Crash report Training / Boss Rematch section from Core ctx keys (report_state_calc.h, 2.0.28 layers audit; no game).
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\report_state_calc_test.exe /Fobuild\report_state_calc_test.obj tests\report_state_calc_test.cpp || exit /b 1
build\report_state_calc_test.exe || exit /b 1
rem Training / Soul Cores state as ctx keys (shared/session_ctx.h, 2.0.28 layers audit; no game).
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\session_ctx_test.exe /Fobuild\session_ctx_test.obj tests\session_ctx_test.cpp || exit /b 1
build\session_ctx_test.exe || exit /b 1
rem the accepted menu action Training takes through menustate (menu/menu_action_slot.h; no game).
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\menu_action_slot_test.exe /Fobuild\menu_action_slot_test.obj tests\menu_action_slot_test.cpp || exit /b 1
build\menu_action_slot_test.exe || exit /b 1
rem Lever shape (lever.h, rewrite M5 F2): StartInfo base, tuning/status table signatures + walk order
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\lever_test.exe /Fobuild\lever_test.obj tests\lever_test.cpp || exit /b 1
build\lever_test.exe || exit /b 1
rem GH #331: game menu / control-off signal checks tolerate the per-build disp32 (runs against the dumps when present)
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\ripsig_test.exe /Fobuild\ripsig_test.obj tests\ripsig_test.cpp || exit /b 1
build\ripsig_test.exe || exit /b 1
rem PJ / PL boot gate: gate decision, journal migration plan, and the boot-list request pattern + vtable slot on the
rem 3.00.02 / 3.00.01 dumps (unit checks always; the dump checks skip without the dumps)
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\psojournal_gate_test.exe /Fobuild\psojournal_gate_test.obj tests\psojournal_gate_test.cpp || exit /b 1
build\psojournal_gate_test.exe || exit /b 1
rem GH #330: every feature of the 3.00.01 report finds its code by pattern on 3.00.01 and 3.00.02 (skips without the dumps)
where py >nul 2>nul && py -I tests\test_r330_relocation.py || exit /b 1
rem #292: RD/PD/W6/WL/RS + every expected callee by pattern on 3.00.01 + 3.00.02; W6 Sleep slot by import name; no pattern spans a boot-time write
where py >nul 2>nul && py -I tests\test_anybuild_r292.py || exit /b 1
rem Outfits tab: the two signatures are unique on 3.00.02 and 3.00.01 and decode to the hand-found sites (skips without the dumps)
where py >nul 2>nul && py -I tests\test_outfit_patterns.py || exit /b 1
rem XPRT even thinning: EPK1-4 sites + the cave return deltas on the saved 3.00.02 / 3.00.01 dumps (skips without dumps)
where py >nul 2>nul && py -I tests\test_xprt_even.py || exit /b 1
where py >nul 2>nul && py -I tests\test_particle_visibility.py || exit /b 1

rem #155425 stale-ini fix: missing [Patches] keys read as shipped, one-time CpuFixDefaultV flip of stale 0s (no game/device).
if not exist build\ptsh mkdir build\ptsh
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\stale_ini_migrate_test.exe /Fobuild\ptsh\ tests\stale_ini_migrate_test.cpp || exit /b 1
build\stale_ini_migrate_test.exe "%~dp0." || exit /b 1
rem #169145 R1/L1OnWine/FGOnWine auto (-1): Windows resolves all three to the old 0, Wine to 1; SpinCutDefaultV flip (no game).
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\spincut_auto_test.exe /Fobuild\ptsh\ tests\spincut_auto_test.cpp || exit /b 1
build\spincut_auto_test.exe "%~dp0." || exit /b 1
rem #169686 DS adaptive sleep: sleeps only when the wait beats the learned timer overshoot (model + real timer, no game).
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\dswake_test.exe /Fobuild\ptsh\ tests\dswake_test.cpp || exit /b 1
build\dswake_test.exe || exit /b 1

rem PTS present-thread start guard (crash report #86): stock race crashes, guarded thread waits (no game/device).
rem objs go to build\ptsh\ so tests that link build\*.obj do not pick up the harness main (#105462)
if not exist build\ptsh mkdir build\ptsh
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\ptstart_harness.exe /Fobuild\ptsh\ tests\ptstart_harness.cpp ..\loading\ptstart.cpp || exit /b 1
build\ptstart_harness.exe || exit /b 1

rem AiTimer120 (half-rate AI step timers count real time at the 120 fps cap): thunks run in the game's value code (no game).
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\aitimer120_test.exe /Fobuild\ptsh\ tests\aitimer120_test.cpp || exit /b 1
build\aitimer120_test.exe || exit /b 1
rem AiLog (GH #256): AI decision log line choice, budget and text (no game).
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\ailog_test.exe /Fobuild\ptsh\ tests\ailog_test.cpp || exit /b 1
build\ailog_test.exe || exit /b 1
rem GroupTimer120 (Groupthink timer count per real time at the 120 fps cap): stock values at full speed, 60 counts/s at any fps, thunk run in the game's value code (no game).
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\groupthink120_test.exe /Fobuild\ptsh\ tests\groupthink120_test.cpp || exit /b 1
build\groupthink120_test.exe || exit /b 1
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\outfits_test.exe /Fobuild\ptsh\ tests\outfits_test.cpp || exit /b 1
build\outfits_test.exe || exit /b 1
%INC% cl /nologo /O2 /EHsc /std:c++17 /W4 /Febuild\outfits_tables_test.exe /Fobuild\ptsh\ tests\outfits_tables_test.cpp || exit /b 1
rem Outfits tab: every piece of the 7 installed outfits validates on the real game tables + fuzz (skips without the game)
where py >nul 2>nul && py -I tests\test_outfit_tables.py || exit /b 1
rem GH #293: Report box / crash report read the Boss Rematch / Training ini + log + sha from Mods\<Name>\ (roster_path_calc.h, roster_dirs.h)
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\roster_path_test.exe /Fobuild\ptsh\ tests\roster_path_test.cpp || exit /b 1
build\roster_path_test.exe || exit /b 1
rem GH #293: the report names the game build from the exe stamp (crash_guards/build_name_calc.h; stamp == patches_gen.h kBuildTimestamp)
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\build_name_test.exe /Fobuild\ptsh\ tests\build_name_test.cpp || exit /b 1
build\build_name_test.exe || exit /b 1
rem report #300: "supported:" on the exe base line follows the pattern checks (crash_guards/supported_calc.h), not the build table
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\supported_test.exe /Fobuild\ptsh\ tests\supported_test.cpp || exit /b 1
build\supported_test.exe || exit /b 1
rem 2.0.28 report-ai: side-mod log names for the report / crash upload (crash_guards/side_logs_calc.h) and the log-tag strip for the crash upload cap (crash_guards/logtag_strip.h)
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\side_logs_test.exe /Fobuild\ptsh\ ..\crash_guards\tests\side_logs_test.cpp || exit /b 1
build\side_logs_test.exe || exit /b 1
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\logtag_strip_test.exe /Fobuild\ptsh\ ..\crash_guards\tests\logtag_strip_test.cpp || exit /b 1
build\logtag_strip_test.exe || exit /b 1
%INC% cl /nologo /O2 /EHsc /std:c++17 /W4 /Febuild\gametick_test.exe /Fobuild\ptsh\ tests\gametick_test.cpp || exit /b 1
build\gametick_test.exe || exit /b 1
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\aiclock120_test.exe /Fobuild\ptsh\ tests\aiclock120_test.cpp || exit /b 1
build\aiclock120_test.exe || exit /b 1
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\aistepreal_sites_test.exe /Fobuild\ptsh\ tests\aistepreal_sites_test.cpp || exit /b 1
build\aistepreal_sites_test.exe || exit /b 1
rem GH #290 AiStepTime: measured half-rate step length (guards, 60/30/120 fps unchanged, #290 replay flips old vs new) + the class
rem site after the approach-rate divide unique on the 3.00.01 / 3.00.02 dumps (skips without them)
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\aisteptime_test.exe /Fobuild\ptsh\ tests\aisteptime_test.cpp || exit /b 1
build\aisteptime_test.exe || exit /b 1
rem GH #291: PL boot-library skip reasons (perf/psojournal_plskip_calc.h) and STALL lines (src/stall_calc.h), no game
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\plskip_test.exe /Fobuild\ptsh\ tests\plskip_test.cpp || exit /b 1
build\plskip_test.exe || exit /b 1
rem #296: PL library device under a wrapper (DLSS / frame gen / overlay proxy) + cache validity per GPU / driver (perf/psojournal_pldev_calc.h)
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\pldev_test.exe /Fobuild\ptsh\ tests\pldev_test.cpp || exit /b 1
build\pldev_test.exe || exit /b 1
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\stall_test.exe /Fobuild\ptsh\ tests\stall_test.cpp || exit /b 1
build\stall_test.exe || exit /b 1
rem GH #298: incomplete-install check (root .asi, no Nioh3Engine.asi, no Mods\): fires on the old-updater layout, never on the full-install layout
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\install_check_test.exe /Fobuild\ptsh\ tests\install_check_test.cpp || exit /b 1
build\install_check_test.exe || exit /b 1
rem GH #297: GamePauseReason order (a level load wins over the stop flags / menu signal) and the freeze cause it feeds
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\pause_reason_test.exe /Fobuild\ptsh\ tests\pause_reason_test.cpp || exit /b 1
build\pause_reason_test.exe || exit /b 1
rem #292 STALL spin line: sampled thread choice, return-address check, module+offset labels (stallip_calc.h)
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\stallip_test.exe /Fobuild\ptsh\ tests\stallip_test.cpp || exit /b 1
build\stallip_test.exe || exit /b 1
rem #299 FileLinger: every way out of the ring closes the handle (refcount 0, ring full, valve); old-vs-new leak replay;
rem RefRelease (vtable +8) byte template unique on the 3.00.01 / 3.00.02 dumps (skips without them) (perf/fhlinger_calc.h)
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\fhlinger_test.exe /Fobuild\ptsh\ tests\fhlinger_test.cpp || exit /b 1
build\fhlinger_test.exe || exit /b 1
rem #299 FileLinger off (the default): no lookup / byte / slot / log / Report line; Verify keeps its rvas.json entries quiet
%INC% cl /nologo /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /Febuild\fhlinger_off_test.exe /Fobuild\ptsh\ tests\fhlinger_off_test.cpp /link kernel32.lib user32.lib || exit /b 1
build\fhlinger_off_test.exe || exit /b 1
rem CharHelpWait (#170620): help loop on a fake job pool (phase-6 jobs once each, shallower jobs never taken) + site bytes vs the dump when present.
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\charhelp_test.exe /Fobuild\ptsh\ tests\charhelp_test.cpp || exit /b 1
build\charhelp_test.exe || exit /b 1
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\help_wrap_test.exe /Fobuild\ptsh\ tests\help_wrap_test.cpp || exit /b 1
build\help_wrap_test.exe || exit /b 1
rem first-launch 'keep the top-right shortcuts?' popup: decision logic (overlayprompt_calc.h); the menu side is tests\run_menu_overlayprompt_test.py
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\overlayprompt_test.exe /Fobuild\ptsh\ tests\overlayprompt_test.cpp || exit /b 1
build\overlayprompt_test.exe || exit /b 1
rem #anybuild: the mod menu's own address check (Frame Gen rows, FreezeGame, pause detection / outfit signals, prompt sample) on the real menu code
%INC% cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE /Febuild\menu_anybuild_test.exe /Fobuild\ptsh\ tests\menu_anybuild_test.cpp /link kernel32.lib user32.lib || exit /b 1
build\menu_anybuild_test.exe || exit /b 1
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\fullrate120_test.exe /Fobuild\ptsh\ tests\fullrate120_test.cpp || exit /b 1
build\fullrate120_test.exe || exit /b 1
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\fgvo_test.exe /Fobuild\ptsh\ tests\fgvo_test.cpp || exit /b 1
build\fgvo_test.exe || exit /b 1
rem FgUiWait (#170894): Present CompositionFence wait value + vtable slot 15 call
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\fguiwait_test.exe /Fobuild\ptsh\ tests\fguiwait_test.cpp || exit /b 1
build\fguiwait_test.exe || exit /b 1
rem FgSpinTrim (#189943): F1 frame-generation pacing margin controller
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\fgpace_test.exe /Fobuild\ptsh\ tests\fgpace_test.cpp || exit /b 1
build\fgpace_test.exe || exit /b 1
rem InputHistCache (#189943): input history panel quads replayed only while the Layout key is unchanged
%INC% cl /nologo /EHsc /std:c++17 /W4 /Isrc /Febuild\inputhist_cache_test.exe /Fobuild\ptsh\ tests\inputhist_cache_test.cpp || exit /b 1
build\inputhist_cache_test.exe || exit /b 1
rem Boss Rush HUD (overlay/rushhud_calc.h): rows + layout fit 720p..4K clear of the game HUD and the corner note
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\rushhud_test.exe /Fobuild\ptsh\ tests\rushhud_test.cpp || exit /b 1
build\rushhud_test.exe || exit /b 1
rem GridProbe/GridFast hook choice (#160086): GridFast = 1 hooks 0x4A2E00 without GridProbe.
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\gridplan_test.exe /Fobuild\ptsh\ tests\gridplan_test.cpp || exit /b 1
build\gridplan_test.exe || exit /b 1
rem ShaderFiles swap / keep / restore rules on a fake game folder (#165259)
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\shaderfile_test.exe /Fobuild\ptsh\ tests\shaderfile_test.cpp ..\perf\shaderfile.cpp || exit /b 1
build\shaderfile_test.exe || exit /b 1

rem GPU particle kernel twin selection and level bounds.
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\pso_ptcl_calc_test.exe /Fobuild\ptsh\ tests\pso_ptcl_calc_test.cpp || exit /b 1
build\pso_ptcl_calc_test.exe || exit /b 1

rem VRS classification and command-list state regression tests (no game/device).
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\vrs_menu_test.exe /Fobuild\vrs_menu_test.obj tests\vrs_menu_test.cpp || exit /b 1
build\vrs_menu_test.exe || exit /b 1
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\vrs_selective_test.exe /Fobuild\vrs_selective_test.obj tests\vrs_selective_test.cpp d3dcompiler.lib || exit /b 1
build\vrs_selective_test.exe || exit /b 1
if not exist build\vrsc mkdir build\vrsc
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\vrs_ceiling_test.exe /Fobuild\vrsc\ tests\vrs_ceiling_test.cpp ..\perf\vrs_ceiling.cpp || exit /b 1
build\vrs_ceiling_test.exe || exit /b 1
rem GH #138 hook-loop breaker: a DXGI function detoured back into the loop must not recurse forever
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\loop_breaker_test.exe /Fobuild\loop_breaker_test.obj tests\loop_breaker_test.cpp || exit /b 1
build\loop_breaker_test.exe || exit /b 1
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\vrs_capture_test.exe /Fobuild\vrs_capture_test.obj tests\vrs_capture_test.cpp || exit /b 1
build\vrs_capture_test.exe || exit /b 1

%INC% ml64 /nologo /c /W3 /Fobuild\caves.obj src\caves.asm || exit /b 1
%INC% ml64 /nologo /c /W3 /Fobuild\wkgate.obj src\wkgate.asm || exit /b 1
%INC% ml64 /nologo /c /W3 /Fobuild\streamspin_caves.obj ..\perf\streamspin_caves.asm || exit /b 1
%INC% ml64 /nologo /c /W3 /Fobuild\kids_micro.obj ..\perf\kids_micro.asm || exit /b 1
rem #188697 SPF/CP look-ahead caves must not fault on a freed look-ahead object (6:50 pm 12-12 crash)
if not exist build\pfc mkdir build\pfc
%INC% ml64 /nologo /c /W3 /Fobuild\pfc\pfcave_shim.obj tests\pfcave_shim.asm || exit /b 1
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\pfcave_test.exe /Fobuild\pfc\ tests\pfcave_test.cpp build\caves.obj build\pfc\pfcave_shim.obj || exit /b 1
build\pfcave_test.exe || exit /b 1
rem GPU barrier batching (gpuopt.cpp): per-slot command-list thunks
%INC% ml64 /nologo /c /W3 /Fobuild\gpuopt_thunks.obj ..\perf\gpuopt_thunks.asm || exit /b 1
rem DQ / P1E7 caves (drawprep.cpp; [Patches] DQ = P1E7 = 0; notes\remaining-work.md 2.5)
%INC% ml64 /nologo /c /W3 /Fobuild\drawprep_caves.obj ..\perf\drawprep.asm || exit /b 1
rem #194914: drawprep::Start on another game build (Grva 0 / a moved loop) never writes over the PE header or resumes into it
%INC% cl /nologo /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /Febuild\drawprep_unknown_build_test.exe /Fobuild\ptsh\ ^
   tests\drawprep_unknown_build_test.cpp build\drawprep_caves.obj /link kernel32.lib || exit /b 1
build\drawprep_unknown_build_test.exe || exit /b 1
rem AS async-slot producer caves (asyncslots.cpp; [Patches] AS = 0; notes\gpu-async-wins.md)
%INC% ml64 /nologo /c /W3 /Fobuild\asyncslots_caves.obj ..\perf\asyncslots.asm || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\asyncslots.obj ..\perf\asyncslots.cpp || exit /b 1
rem JT body is Nioh3Diagnostics.dll. The caves stay here: they are the hook (Rule 3).
%INC% ml64 /nologo /c /W3 /Fobuild\jt_caves.obj ..\perf\jt.asm || exit /b 1
rem PM SyncInterval writer probes (pmode.cpp; [Debug] PresentModeLog = 1; notes\vrr-present.md)
%INC% ml64 /nologo /c /W3 /Fobuild\pmode_caves.obj ..\perf\pmode.asm || exit /b 1
rem %INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
rem    /Fobuild\jt.obj ..\perf\jt.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\drawprep.obj ..\perf\drawprep.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\meshflags.obj ..\perf\meshflags.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\dllmain.obj src\dllmain.cpp || exit /b 1
rem patch-site primitives (PE walk, AOB scan, near alloc, rel32): patcher.cpp (rewrite M3 step 2)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\patcher.obj src\patcher.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\updatecheck.obj src\updatecheck.cpp || exit /b 1
rem Grva() pattern table for fixed game RVAs (gamerva.h / rvas.json; tools\gen_rvas.py)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\gamerva.obj src\gamerva.cpp || exit /b 1

rem in-game overlay (d3d12.dll / dxgi.dll are loaded at run time - no import dependency)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\osd.obj ..\overlay\osd.cpp || exit /b 1
rem DXGI diag body is Nioh3Diagnostics.dll. The Forward template stays in the header.
rem %INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
rem    /Fobuild\dxgidiag.obj ..\crash_guards\dxgidiag.cpp || exit /b 1
rem HitchLog body is Nioh3Diagnostics.dll. [Debug] HitchLog = 1 stays. This ASI only calls the shim.
rem mod menu (xinput / dinput8 are loaded at run time too)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\menu.obj src\menu.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\savefiles.obj ..\loading\savefiles.cpp || exit /b 1
rem native save library (savelib.cpp): Saves page operations without Python (works under Wine/Proton)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\savelib.obj ..\loading\savelib.cpp || exit /b 1
rem   savelib layers: savecrypt (cipher, checksum, validation) and savetree (paths, files, JSON, verified copies)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\savecrypt.obj ..\loading\savecrypt.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\savetree.obj ..\loading\savetree.cpp || exit /b 1
rem GPU barrier batching (notes\gpu-barriers.md; [GpuOpt] Barriers = 0 by default)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\gpuopt.obj ..\perf\gpuopt.cpp || exit /b 1
rem VRS ceiling unit (vrs_ceiling.cpp, rewrite M5 F6: [Perf] Vrs*, live tuning; gpuopt calls it from its slow path)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\vrs_ceiling.obj ..\perf\vrs_ceiling.cpp || exit /b 1
rem MemStats body is Nioh3Diagnostics.dll. [Profiler] MemStats = 0 stays.
rem %INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
rem    /Fobuild\memstats.obj ..\overlay\memstats.cpp || exit /b 1
rem CM per-draw constant buffers mirrored into VRAM (upmirror.cpp; [GpuOpt] CbvMirror = 0; notes\root-cause-vram-streaming.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\upmirror.obj ..\perf\upmirror.cpp || exit /b 1
rem FGS: GPU time per ECL call site ([Profiler] FgStamp = 0; #168393)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\fgstamp.obj ..\perf\fgstamp.cpp || exit /b 1
rem GPUProf body is Nioh3Diagnostics.dll. [Profiler] GPUProf = 0 stays. Hooks stay in gpuopt.
rem %INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
rem    /Fobuild\gpuprof.obj ..\perf\gpuprof.cpp || exit /b 1
rem SP body is Nioh3Diagnostics.dll. [Profiler] SP = 0 stays. Measurement only, no game patch.
rem PSO bytecode swap and VRS per-PSO capture are Nioh3FpsShaders.dll (TASK #196308). Ini keys stay. The ASI shim is fs_forward.cpp.
rem %INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
rem    /Fobuild\psoswap.obj ..\perf\psoswap.cpp || exit /b 1
rem %INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
rem    /Fobuild\vrs_capture.obj ..\perf\vrs_capture.cpp || exit /b 1
rem GI gather light-group probe / merge ([Debug] GIProbe = 0, [Patches] GIMerge = 0; notes\gi-highest-audit.md s6)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\gimerge.obj ..\perf\gimerge.cpp || exit /b 1
rem tile-mapping census / merge ([Profiler] TileStats = 0, [GpuOpt] TileBatch = 0; notes\gpu-tiles.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\tilestats.obj ..\perf\tilestats.cpp || exit /b 1
rem LM, LoadStats, and Inflate bodies are Nioh3Streaming.dll (TASK #196279). Ini keys stay. The ASI shim is st_forward.cpp.
rem FileLinger body is Nioh3Diagnostics.dll. [Patches] FileLinger = 0 stays.
rem %INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
rem    /Fobuild\fhlinger.obj ..\perf\fhlinger.cpp || exit /b 1
rem FnProbe body is Nioh3Diagnostics.dll. [Debug] FnProbe = 0 stays.
rem %INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
rem    /Fobuild\fnprobe.obj ..\loading\fnprobe.cpp || exit /b 1
rem OSS probe: Octree split / stream-in pump / save snapshot timers ([Debug] OctreeProbe/StreamPumpProbe/SaveSnapProbe = 0; #152382)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\ossprobe.obj ..\perf\ossprobe.cpp || exit /b 1
%INC% ml64 /nologo /c /W3 /Fobuild\ossprobe_thunks.obj ..\perf\ossprobe.asm || exit /b 1
rem UQ UiQuadMirror: UI quad builder on a cached copy of its write-combined vertex buffer ([Debug] UiQuadMirror = 0; #170805)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\uimirror.obj ..\perf\uimirror.cpp || exit /b 1
rem PadLatency: controller input -> Present / GPU-done latency ([Debug] PadLatency = 0 by default; notes\pad-latency.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\padlat.obj ..\input\padlat.cpp || exit /b 1
rem Tour: automatic stage / point tour, saves blocked ([Debug] Tour = 0 by default; notes\tour-mode.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\tour.obj ..\input\tour.cpp || exit /b 1
rem VirtualPad / KeepRunningUnfocused: pipe-driven test input, no OS input ([Debug] VirtualPad = KeepRunningUnfocused = 0; notes\virtual-input.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\vpad.obj ..\input\vpad.cpp || exit /b 1
rem skip the post-load "press to continue" tip page ([General] AutoContinueLoad = 0 by default; notes\auto-continue-load.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\autocont.obj ..\loading\autocont.cpp || exit /b 1
rem PadListGuard: a null link in the pad manager's list walks ends the walk instead of crashing ([General] PadListGuard = 1; GitHub #79 / #55)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\padguard.obj ..\crash_guards\padguard.cpp || exit /b 1
rem SonyPad: a PlayStation pad read through the game's HID path is hidden from the game while the mod menu is open (GitHub #223)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\sonypad.obj ..\input\sonypad.cpp || exit /b 1
rem PadMapLock: key-config pad map rebuild and the per-frame pad walks share one lock ([General] PadMapLock = 1; GitHub #51 / #87 / #88)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\padmaplock.obj ..\input\padmaplock.cpp || exit /b 1
rem AiChainGuard: a boss AI chain list copy that runs into unreadable memory ends at the last readable row ([General] AiChainGuard = 1; GitHub #95 / #30)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\aichainguard.obj ..\fps120\aichainguard.cpp || exit /b 1
rem CharHelpWait stays here: Scheduler0 help-runs the character phase-6 jobs ([Perf] CharHelpWait = 0; #170620).
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\charhelp.obj ..\fps120\charhelp.cpp || exit /b 1
rem AiTimer120, GroupTimer120, FullRate120: Nioh3FramePacing.dll (TASK #196252). The ASI calls them through fp_forward.cpp.
rem MotionGuard: missing or freed motion data in two game animation reads = "no motion data" instead of a crash ([General] MotionGuard = 1; GitHub #143 / #144)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\motionguard.obj ..\crash_guards\motionguard.cpp || exit /b 1
rem ResInfoGuard: a resource header whose sizes do not add up is rejected instead of a breakpoint ([General] ResInfoGuard = 1; GitHub #145)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\resinfoguard.obj ..\crash_guards\resinfoguard.cpp || exit /b 1
rem BannerGuard: an area-name banner closed by a pause while it starts skips its text instead of crashing ([General] BannerGuard = 1; GitHub #213)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\bannerguard.obj ..\crash_guards\bannerguard.cpp || exit /b 1
rem DeviceResetGuard: a failed display reset (VSync / Frame Generation change) is retried while frames are held ([General] DeviceResetGuard = 1; GitHub #215)
%INC% ml64 /nologo /c /W3 /Fobuild\devresetguard_caves.obj ..\crash_guards\devresetguard.asm || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\devresetguard.obj ..\crash_guards\devresetguard.cpp || exit /b 1
rem HidPollOnChange: PlayStation pad HID rescans on plug/unplug instead of every 500 ms ([Perf] HidPollOnChange = 0; board #747)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\hidpoll.obj ..\input\hidpoll.cpp || exit /b 1
rem AssertGuard: a game assert logs its message and the game continues instead of closing on its debug break ([General] AssertGuard = 1; GitHub #153)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\assertguard.obj ..\crash_guards\assertguard.cpp || exit /b 1
rem HoldKeyGap: a move key between two uneven frames is tested instead of skipped ([General] HoldKeyGap = 0; human #120716)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\holdkeygap.obj ..\input\holdkeygap.cpp || exit /b 1
rem SkipBootNotice ([Debug] SkipBootNotice = -1: on only in Tour / VirtualPad sessions; notes\autosave-notice.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\bootnotice.obj ..\overlay\bootnotice.cpp || exit /b 1
rem ReadProbe, LoadOnly, Prefetch, ReadFix, the read dispatcher, TSY/SH, and PTS are Nioh3Streaming.dll (TASK #196279).
rem GF/W6/RWb words stay in this ASI. ptstart_harness above still compiles ptstart.cpp for its own exe.
rem PJ PSO journal + title-screen prewarm ([Patches] PJ = 0; notes\stutter.md 3.1)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\psojournal.obj ..\perf\psojournal.cpp || exit /b 1
rem PJ desc serialization (psojournal_ser.cpp, rewrite M5 F10 split from psojournal.cpp)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\psojournal_ser.obj ..\perf\psojournal_ser.cpp || exit /b 1
rem PJ journal file + writer thread (psojournal_file.cpp, rewrite M5 F10 split from psojournal.cpp)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\psojournal_file.obj ..\perf\psojournal_file.cpp || exit /b 1
rem PJ PL boot pipeline library (psojournal_pl.cpp, rewrite M5 F10 split from psojournal.cpp)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\psojournal_pl.obj ..\perf\psojournal_pl.cpp || exit /b 1
rem PJ boot gate + title-screen prewarm (psojournal_prewarm.cpp, rewrite M5 F10 split from psojournal.cpp)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\psojournal_prewarm.obj ..\perf\psojournal_prewarm.cpp || exit /b 1
rem PJ / PL boot gate signal: the game's boot-list request (psojournal_bootlist.cpp; psojournal_gate_calc.h)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\psojournal_bootlist.obj ..\perf\psojournal_bootlist.cpp || exit /b 1
rem present mode body is Nioh3FramePacing.dll (TASK #196252). pmode.asm caves stay on this link.
rem SkipFx diagnostic skip list for the cost-vs-looks audit (skipfx.cpp; [Debug] SkipFx = 0; notes\cost-vs-looks.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\skipfx.obj ..\perf\skipfx.cpp || exit /b 1
rem SkipFx / XHALF stateless ini readers (skipfx_ini.cpp; psoswap reads IniWants; #159687)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\skipfx_ini.obj ..\perf\skipfx_ini.cpp || exit /b 1
rem LiveCtl body is Nioh3Diagnostics.dll. [Debug] LiveCtl = 0 stays. No game patch.
rem RB Resizable BAR check + one-time notice ([General] ReBarNotice = 1; notes\rebar-fix-v3.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\rebar.obj ..\perf\rebar.cpp || exit /b 1
rem SBM meshlet scene-buffer mirror ([GpuOpt] SceneBufMirror = 0, [Profiler] SceneBufProbe = 0; notes\rebar-fix-v3.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\scenemirror.obj ..\perf\scenemirror.cpp || exit /b 1
rem DSC DrawSubmit counter (dsubcount.cpp, [Profiler] DrawSubmitCount = 0; #169579)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\dsubcount.obj ..\perf\dsubcount.cpp || exit /b 1
rem MLP meshlet probe CPU half + MpcCheck self-check + MPCS caves (mlprobe.cpp / mpccheck.cpp / mpcskip.asm; notes\meshlet-frontend.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\mlprobe.obj ..\perf\mlprobe.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\mpccheck.obj ..\perf\mpccheck.cpp || exit /b 1
%INC% ml64 /nologo /c /W3 /Fobuild\mpcskip_caves.obj ..\perf\mpcskip.asm || exit /b 1
rem TR, TSTATE, RTP, FLP and FPW bodies are Nioh3FramePacing.dll (TASK #196252). Ini keys stay. The ASI shim is fp_forward.cpp.
rem PM graphics-PSO lookup memo (psomemo.cpp; [Patches] PM = 0; notes\cpu-bound-midrange.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\psomemo.obj ..\perf\psomemo.cpp || exit /b 1
rem BKS back-end census + KL kick limit (bkstats.cpp; [Profiler] Backend = 0, [Tuning] KL_Div = 0; notes\renderer\backend.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\bkstats.obj ..\overlay\bkstats.cpp || exit /b 1
rem render-node timer and FO frame overlap are Nioh3FramePacing.dll (TASK #196252). The ASI shim is fp_forward.cpp.
rem ReplayProf body is Nioh3Diagnostics.dll. Frame overlap body is Nioh3FramePacing.dll.
rem %INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
rem    /Fobuild\replayprof.obj ..\perf\replayprof.cpp || exit /b 1
rem %INC% ml64 /nologo /c /W3 /Fobuild\replayprof_thunks.obj ..\perf\replayprof.asm || exit /b 1
rem CBU per-draw constant uploads (cbvupload.cpp; [Patches] CBS / CBN / CBT = 0; notes\renderer\cbv-upload.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\cbvupload.obj ..\perf\cbvupload.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\cbvstage.obj ..\perf\cbvstage.cpp || exit /b 1
rem same-look package: VSMA + update-rate knobs LPVR / SKYR / FOGT / CLDR (samelook.cpp / .asm; all default off; notes\same-look-package.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\samelook.obj ..\perf\samelook.cpp || exit /b 1
%INC% ml64 /nologo /c /W3 /Fobuild\samelook_caves.obj ..\perf\samelook.asm || exit /b 1
rem Extra performance (changes the look): XCLD XFOG XGI XSHD XSHF XLOD XTER XPRT XAO (extraperf.cpp / .asm; [ExtraPerf]; notes\extra-performance-settings.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\extraperf.obj ..\perf\extraperf.cpp || exit /b 1
rem Extra performance patch-site wiring (extraperf_install.cpp, rewrite M5 F3; dllmain lends expGroup + findItem)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\extraperf_install.obj ..\perf\extraperf_install.cpp || exit /b 1
%INC% ml64 /nologo /c /W3 /Fobuild\extraperf_caves.obj ..\perf\extraperf.asm || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\crashreport.obj ..\crash_guards\crashreport.cpp || exit /b 1
rem #64882 menu Report box sender (reportsend.cpp: POST /api/report, scrub, local copy in Nioh3Reports)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\reportsend.obj ..\crash_guards\reportsend.cpp || exit /b 1
rem #97638 performance snapshot for player reports and crash records (perfsnap.cpp; fed by osd's Present hook) + its unit test
rem   (test objects in build\pst\ since #187093, so the incremental release perfsnap.obj below is never overwritten)
if not exist build\pst mkdir build\pst
%INC% cl /nologo /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /Febuild\perfsnap_test.exe /Fobuild\pst\ tests\perfsnap_test.cpp ..\overlay\perfsnap.cpp || exit /b 1
build\perfsnap_test.exe build\perfsnap_sample.json build\perfsnap_sample.txt >nul || exit /b 1
rem PerfSnap body is Nioh3Diagnostics.dll. The unit test above still compiles its own copy.
rem [Latency] FrameWarp (Mode A FG-off + Mode B FSR FG-on presentCallback): offline math/ring/predictor unit test + release obj
if not exist build\fwt mkdir build\fwt
%INC% cl /nologo /EHsc /std:c++17 /W4 /D_CRT_SECURE_NO_WARNINGS /Febuild\fwarp_test.exe /Fobuild\fwt\ tests\fwarp_test.cpp || exit /b 1
build\fwarp_test.exe || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\fwarp.obj ..\perf\fwarp.cpp || exit /b 1
rem #166315 CLOCK log core (clockhealth_core.h, used by hitchlog.cpp): synthetic clock faults -> flags
%INC% cl /nologo /EHsc /std:c++17 /W4 /D_CRT_SECURE_NO_WARNINGS /Febuild\clockhealth_test.exe /Fobuild\ tests\clockhealth_test.cpp || exit /b 1
build\clockhealth_test.exe || exit /b 1
rem #185936 few-cores gate for AX/PD (+AW); LW2 ungated #189733
%INC% cl /nologo /EHsc /std:c++17 /W4 /D_CRT_SECURE_NO_WARNINGS /Febuild\fewcores_test.exe /Fobuild\ tests\fewcores_test.cpp || exit /b 1
build\fewcores_test.exe || exit /b 1
rem who crashed: our mod / another mod / driver / Windows / game, unload trace (crashblame.cpp; human #94391/#94396)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\crashblame.obj ..\crash_guards\crashblame.cpp || exit /b 1
rem GPU removal reason for crash records (#96825) + its offline test with a fake removed device
rem v1.9.x (release line): the test objs go to build\ptsh\ and the asi links this release-flag build\devremoved.obj (#187093 finding fixed).
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\devremoved.obj ..\crash_guards\devremoved.cpp || exit /b 1
%INC% cl /nologo /EHsc /std:c++17 /W3 /DUNICODE /D_UNICODE /Febuild\devremoved_test.exe /Fobuild\ptsh\ tests\devremoved_test.cpp ..\crash_guards\devremoved.cpp || exit /b 1
build\devremoved_test.exe || exit /b 1
rem LOADTIME + ASSETS (assetlog.cpp; hooks only with [Debug] AssetLog = 1, default 0): per-load times, asset failures / slow / Mod Forge loads for reports
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\assetlog.obj src\assetlog.cpp || exit /b 1
if not exist build\alt mkdir build\alt
%INC% cl /nologo /Od /EHsc /std:c++17 /W4 /UNDEBUG /Febuild\assetlog_test.exe /Fobuild\alt\ tests\assetlog_test.cpp || exit /b 1
build\assetlog_test.exe || exit /b 1
rem ASSETS signatures: unique on 3.00.02 and 3.00.01, decode to the hand-found functions, caller counts (skips without the dumps)
where py >nul 2>nul && py -I tests\test_assetlog_patterns.py || exit /b 1
rem Inflate on 3.00.02 / 3.00.01 (#load-opt): masked wrapper bodies unique, displacement-only wildcards, call sites (skips without the dumps)
where py >nul 2>nul && py -I tests\test_zinflate_patterns.py || exit /b 1
rem #anybuild: every SitesOk-gated feature: its fixed addresses (rvas.json used_in) unique on 3.00.02 + 3.00.01, wildcards displacement-only (skips without the dumps)
where py >nul 2>nul && py -I tests\test_anybuild_sites.py || exit /b 1
rem #anybuild boot sites P12 / WC / AS0, groups W6 / W6W / M2S / GP, PTS context: unique on 3.00.02 + 3.00.01, original bytes, displacement-only wildcards
where py >nul 2>nul && py -I tests\test_anybuild_boot_patterns.py || exit /b 1
rem #anybuild menu: the menu's gate addresses resolve on 3.00.02 + 3.00.01 and its byte checks (game menu / control-off / input-block code, XInput slot) pass there
where py >nul 2>nul && py -I tests\test_anybuild_menu_sites.py || exit /b 1
rem #192866 freeze heartbeat (heartbeat.cpp; [Debug] Heartbeat = 1): ring/format test + [Debug] Dred 0 -> 1 migration (no game)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\heartbeat.obj src\heartbeat.cpp || exit /b 1
if not exist build\hbt mkdir build\hbt
%INC% cl /nologo /Od /EHsc /std:c++17 /W4 /UNDEBUG /Febuild\heartbeat_test.exe /Fobuild\hbt\ tests\heartbeat_test.cpp || exit /b 1
build\heartbeat_test.exe || exit /b 1
rem #292 previous-session log name + report section header (common/logprev_calc.h)
%INC% cl /nologo /Od /EHsc /std:c++17 /W4 /UNDEBUG /Febuild\logprev_test.exe /Fobuild\hbt\ tests\logprev_test.cpp || exit /b 1
build\logprev_test.exe || exit /b 1
rem #292 hitchlog fed from the FG proxy present and the bottom present, once per frame (hitchfeed_calc.h)
%INC% cl /nologo /Od /EHsc /std:c++17 /W4 /UNDEBUG /Febuild\hitchfeed_test.exe /Fobuild\hbt\ tests\hitchfeed_test.cpp || exit /b 1
build\hitchfeed_test.exe || exit /b 1
rem #913 own-process thread walk (ownthreads.h, used by perfsnap + heartbeat + FLP): same set as Toolhelp, exits seen
if not exist build\owt mkdir build\owt
%INC% cl /nologo /O2 /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /Febuild\ownthreads_test.exe /Fobuild\owt\ tests\ownthreads_test.cpp || exit /b 1
build\ownthreads_test.exe >nul || exit /b 1
rem #203880 known-build Resolve fast path: exact original bytes required (another mod's hook in a wildcard span is skipped)
if not exist build\kst mkdir build\kst
%INC% cl /nologo /Od /EHsc /std:c++17 /W4 /WX /UNDEBUG /Febuild\knownsite_test.exe /Fobuild\kst\ tests\knownsite_test.cpp || exit /b 1
build\knownsite_test.exe || exit /b 1
rem GH #152: GpuOpt patches only command-list vtables owned by the D3D12 runtime, never a proxy (ReShade dxgi.dll)
%INC% cl /nologo /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /Febuild\listowner_test.exe /Fobuild\ tests\listowner_test.cpp || exit /b 1
build\listowner_test.exe || exit /b 1
rem GH #133/#134 presenter role: a DLSS-G pacer thread (no game frame) must not draw on the game queue (no game/device)
if not exist build\prt mkdir build\prt
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\presenter_role_test.exe /Fobuild\prt\ tests\presenter_role_test.cpp || exit /b 1
build\presenter_role_test.exe || exit /b 1
rem #154769 FG rates: Ally/Proton FG proxy presents count as rendered frames; PC thread mode unchanged
if not exist build\fgr mkdir build\fgr
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\fgrates_test.exe /Fobuild\fgr\ tests\fgrates_test.cpp || exit /b 1
build\fgrates_test.exe || exit /b 1
rem version resource: CompanyName marks our mods for crashblame (#94704)
%INC% rc /nologo /fo build\nioh3_version.res ..\shared\nioh3_version.rc || exit /b 1
rem ShaderFiles body is Nioh3FpsShaders.dll (TASK #196308). The embedded shader bytes are in that DLL. The ASI shim is fs_forward.cpp.
rem %INC% rc /nologo /fo build\shaderfile.res ..\perf\shaderfile.rc || exit /b 1
rem %INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\shaderfile.obj ..\perf\shaderfile.cpp || exit /b 1
rem automatic crash upload (crashupload.cpp; [Report] CrashUpload = 1, CrashUrl; bridge #64881)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\crashupload.obj ..\crash_guards\crashupload.cpp || exit /b 1
rem input ring (inputlog.cpp; controller edges, hotkeys, mod-menu selections; #64888)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\inputlog.obj ..\input\inputlog.cpp || exit /b 1
rem v1.9.17-v1.9.19 CPU/GPU wins + VFX telemetry (poolopt, dxb_pack, gpu_uploadheap, vfxstats)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\poolopt.obj ..\perf\poolopt.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\dxb_pack.obj ..\perf\dxb_pack.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\gpu_uploadheap.obj ..\perf\gpu_uploadheap.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\vfxstats.obj ..\overlay\vfxstats.cpp || exit /b 1
if not exist build\vfx mkdir build\vfx
%INC% cl /nologo /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /Febuild\vfxstats_test.exe /Fobuild\vfx\ tests\vfxstats_test.cpp || exit /b 1
build\vfxstats_test.exe || exit /b 1
rem Shrine launcher mid-game live-reload watcher (named event + .shrine-reload file fallback; no game)
%INC% cl /nologo /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /Febuild\shrine_live_test.exe /Fobuild\ptsh\ tests\shrine_live_test.cpp || exit /b 1
build\shrine_live_test.exe || exit /b 1
rem Diagnostics shim. Profiler bodies are Nioh3Diagnostics.dll. Hooks stay in this ASI.
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\dg_forward.obj src\dg_forward.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\fp_forward.obj src\fp_forward.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\st_forward.obj src\st_forward.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\pso_client.obj ..\perf\pso_client.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\pso_ptcl.obj ..\perf\pso_ptcl.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\vrs_capture.obj ..\perf\vrs_capture.cpp || exit /b 1
%INC% link /nologo /DLL /RELEASE /OUT:bin\Nioh3EngineFix.asi /PDB:build\Nioh3EngineFix.pdb /DEBUG:FULL /OPT:REF /OPT:ICF ^
   /DYNAMICBASE /NXCOMPAT /MACHINE:X64 ^
   /MERGE:schedbss=.data /MERGE:drgdata=.data /MERGE:dpdata=.data /MERGE:jtdata=.data /MERGE:pmdata=.data ^
   /MERGE:asdata=.data /MERGE:mpdata=.data /MERGE:expdata=.data /MERGE:latdata=.data /MERGE:wsdata=.data ^
   /MERGE:wldata=.data /MERGE:pfdata=.data /MERGE:sprdata=.data /MERGE:xdata=.data /MERGE:gldata=.data ^
   /MERGE:bpodata=.data /MERGE:fgdata=.data /MERGE:fwpdata=.data /MERGE:hvdata=.data /MERGE:scheddata=.data ^
   /MERGE:ssdata=.data /MERGE:kmdata=.data ^
 build\ossprobe.obj build\ossprobe_thunks.obj build\uimirror.obj   build\updatecheck.obj build\gamerva.obj build\crashreport.obj build\crashblame.obj build\devremoved.obj build\nioh3_version.res build\crashupload.obj build\reportsend.obj build\inputlog.obj build\autocont.obj build\bootnotice.obj build\padguard.obj build\padmaplock.obj build\aichainguard.obj build\charhelp.obj build\motionguard.obj build\resinfoguard.obj build\bannerguard.obj build\hidpoll.obj build\assertguard.obj build\holdkeygap.obj build\padlat.obj build\tour.obj build\vpad.obj build\tilestats.obj build\dllmain.obj build\dg_forward.obj build\fp_forward.obj build\st_forward.obj build\pso_client.obj build\pso_ptcl.obj build\vrs_capture.obj build\patcher.obj build\osd.obj build\menu.obj build\savefiles.obj build\savelib.obj build\savecrypt.obj build\savetree.obj build\gpuopt.obj build\vrs_ceiling.obj build\gimerge.obj build\skipfx.obj build\skipfx_ini.obj build\fgstamp.obj build\psojournal.obj build\psojournal_ser.obj build\psojournal_file.obj build\psojournal_pl.obj build\psojournal_prewarm.obj build\psojournal_bootlist.obj build\upmirror.obj build\rebar.obj build\scenemirror.obj build\drawprep.obj build\meshflags.obj build\drawprep_caves.obj build\jt_caves.obj build\pmode_caves.obj build\asyncslots.obj build\asyncslots_caves.obj build\psomemo.obj build\bkstats.obj build\cbvupload.obj build\cbvstage.obj build\samelook.obj build\samelook_caves.obj build\extraperf.obj build\extraperf_install.obj build\extraperf_caves.obj build\mlprobe.obj build\dsubcount.obj build\mpccheck.obj build\mpcskip_caves.obj build\caves.obj build\streamspin_caves.obj build\kids_micro.obj build\poolopt.obj build\dxb_pack.obj build\gpu_uploadheap.obj build\vfxstats.obj build\fwarp.obj build\gpuopt_thunks.obj build\heartbeat.obj build\assetlog.obj build\sonypad.obj build\devresetguard.obj build\devresetguard_caves.obj build\wkgate.obj kernel32.lib user32.lib shell32.lib winhttp.lib advapi32.lib bcrypt.lib version.lib || exit /b 1
copy /y Nioh3EngineFix.ini bin\ >nul
rem Ship the Python helpers (only used with [SaveFiles] Native = 0; the default native path needs no Python).
py ..\..\tools\saves\build_package.py || exit /b 1
py ..\..\tools\saves\build_live_package.py || exit /b 1
if not exist bin\save_helpers mkdir bin\save_helpers
copy /y ..\..\tools\saves\dist\SaveSlots-after-exit.pyz bin\save_helpers\ >nul || exit /b 1
copy /y ..\..\tools\saves\dist\SaveSlots-live-title.pyz bin\save_helpers\ >nul || exit /b 1
echo built %~dp0bin\Nioh3EngineFix.asi
endlocal
