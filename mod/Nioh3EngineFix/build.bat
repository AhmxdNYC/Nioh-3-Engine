@echo off
rem Build Nioh3EngineFix.asi (Release x64, /O2, static CRT /MT). Needs MSVC (cl, ml64, link) + Windows SDK.
rem Finds a toolchain in this order: already on PATH (Developer prompt / CI), the portable MSVC at
rem ..\..\tools\msvc\setup_x64.bat (this PC), or Visual Studio / Build Tools via vswhere.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
rem #162114 quiet gate: wait while a live fps measurement holds a measuring lock (uo quiet.py wait-lock; exit 11 after
rem QG_LOCK_WAIT_MIN, default 120). QG_BUILD_NOWAIT=1 skips it (CI); no uo checkout or no py = no wait.
if not defined UO_ROOT set "UO_ROOT=%USERPROFILE%\universal-optimizer"
if "%QG_BUILD_NOWAIT%"=="1" goto :qgdone
if not exist "%UO_ROOT%\tools\harness\quiet.py" goto :qgdone
where py >nul 2>nul || goto :qgdone
py -I "%UO_ROOT%\tools\harness\quiet.py" wait-lock
if not "%ERRORLEVEL%"=="0" (echo ERROR: an fps measurement still holds the measuring lock, or the lock check itself failed - build not started & exit /b %ERRORLEVEL%)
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

rem what this mod's own manifest.ini has to say (that it parses is the core's test)
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
py -I "%~dp0tests\pad_guards_early_test.py" || (echo ERROR: pad_guards_early_test failed & exit /b 1)
rem regenerate the patch table header from patches.json when Python is available (it is checked in anyway)
where py >nul 2>nul && py -I tools\gen_header.py || (echo ERROR: gen_header.py failed & exit /b 1)
where py >nul 2>nul && py -I tools\generate_menu_defaults.py --check || (echo ERROR: packaged menu defaults stale & exit /b 1)
where py >nul 2>nul && py -I tools\generate_flip_keys.py --check || (echo ERROR: stale-ini flip keys differ from packaged-ini history - run tools\generate_flip_keys.py & exit /b 1)
rem fixed game RVAs: rvas.json -> src\rvas_gen.h must be current; warn about any raw base + RVA left (tools\check_fixed_rvas.py)
where py >nul 2>nul && py -I tools\gen_rvas.py --check || echo WARNING: rvas.json / rvas_gen.h out of date - run tools\gen_rvas.py with a decrypted dump
if not exist build mkdir build
where py >nul 2>nul && py -I ..\..\tools\check_fixed_rvas.py > build\fixed_rvas.txt 2>&1 || echo WARNING: raw fixed game RVAs left - see build\fixed_rvas.txt

if not exist build mkdir build
if not exist bin mkdir bin

rem 2.0.28 log tags: "[enginefix][level][area] " on every Log line (..\common\n3logtag.h), built as C++ here (C in Training)
%INC% cl /nologo /TP /EHsc /std:c++17 /W4 /Febuild\n3logtag_test.exe /Fobuild\n3logtag_test.obj ..\common\tests\n3logtag_test.c || exit /b 1
build\n3logtag_test.exe || exit /b 1
rem Preset startup persistence and VRS independence (no game/device).
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\extraperf_menu_test.exe /Fobuild\extraperf_menu_test.obj tests\extraperf_menu_test.cpp || exit /b 1
build\extraperf_menu_test.exe || exit /b 1
rem SRT: may a driver's descriptors be compared (software driver, no graphics card)
%INC% cl /nologo /EHsc /std:c++17 /W4 /WX /Febuild\srt_driver_test.exe /Fobuild\srt_driver_test.obj tests\srt_driver_test.cpp || exit /b 1
build\srt_driver_test.exe || exit /b 1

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
if defined NIOH3_PTCL_DUMPS if exist "D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe" if "%NIOH3_PTCL_DUMPS:30101=%"=="%NIOH3_PTCL_DUMPS%" set "NIOH3_PTCL_DUMPS=%NIOH3_PTCL_DUMPS%;D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe"
set "PTCL_ARGS="
rem A PC without the dumps skips the FOR line: cmd stops with a syntax error on it when the variable is not set, "if defined" or not.
if not defined NIOH3_PTCL_DUMPS goto :ptcl_run
for %%d in ("%NIOH3_PTCL_DUMPS:;=" "%") do call set "PTCL_ARGS=%%PTCL_ARGS%% %%d"
:ptcl_run
build\particlepatch_test.exe %PTCL_ARGS% >build\particlepatch_test.txt || (type build\particlepatch_test.txt & exit /b 1)

rem Report/update/save links open via Explorer without SteamAppId (Steam 'Game already running' after quit; no game).
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\shellopen_test.exe /Fobuild\shellopen_test.obj tests\shellopen_test.cpp || exit /b 1
build\shellopen_test.exe || exit /b 1
rem VRR startup rule (FramePacing ready AND the saved setting) and the online guard (perf/vrr_start_calc.h; no game).
%INC% cl /nologo /EHsc /std:c++17 /W4 /WX /Febuild\vrr_start_test.exe /Fobuild\vrr_start_test.obj tests\vrr_start_test.cpp || exit /b 1
build\vrr_start_test.exe || exit /b 1
rem The profilers' line into the log opens in either order of Publish (loader thread) and LogReady (worker) (src/diag_feed.cpp; no game).
%INC% cl /nologo /EHsc /std:c++17 /W4 /WX /Febuild\diag_feed_test.exe /Fobuild\diag_feed_test.obj tests\diag_feed_test.cpp || exit /b 1
for %%o in (publish ready race) do build\diag_feed_test.exe %%o || exit /b 1
%INC% cl /nologo /EHsc /std:c++17 /W4 /WX /Febuild\ef_early_test.exe /Fobuild\ef_early_test.obj tests\ef_early_test.cpp || exit /b 1
build\ef_early_test.exe || exit /b 1
rem Training / Soul Cores state as ctx keys (shared/session_ctx.h, 2.0.28 layers audit; no game).
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\session_ctx_test.exe /Fobuild\session_ctx_test.obj tests\session_ctx_test.cpp || exit /b 1
build\session_ctx_test.exe || exit /b 1
rem Lever shape (lever.h, rewrite M5 F2): StartInfo base, tuning/status table signatures + walk order
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\lever_test.exe /Fobuild\lever_test.obj tests\lever_test.cpp || exit /b 1
build\lever_test.exe || exit /b 1
rem PJ / PL boot gate: gate decision, journal migration plan, and the boot-list request pattern + vtable slot on the
rem 3.00.02 / 3.00.01 dumps (unit checks always; the dump checks skip without the dumps)
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\psojournal_gate_test.exe /Fobuild\psojournal_gate_test.obj tests\psojournal_gate_test.cpp || exit /b 1
build\psojournal_gate_test.exe || exit /b 1
rem GH #330: every feature of the 3.00.01 report finds its code by pattern on 3.00.01 and 3.00.02 (skips without the dumps)
where py >nul 2>nul && py -I tests\test_r330_relocation.py || exit /b 1
rem #292: RD/PD/W6/WL/RS + every expected callee by pattern on 3.00.01 + 3.00.02; W6 Sleep slot by import name; no pattern spans a boot-time write
where py >nul 2>nul && py -I tests\test_anybuild_r292.py || exit /b 1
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

rem GH #291: PL boot-library skip reasons (perf/psojournal_plskip_calc.h), no game
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\plskip_test.exe /Fobuild\ptsh\ tests\plskip_test.cpp || exit /b 1
build\plskip_test.exe || exit /b 1
rem #296: PL library device under a wrapper (DLSS / frame gen / overlay proxy) + cache validity per GPU / driver (perf/psojournal_pldev_calc.h)
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\pldev_test.exe /Fobuild\ptsh\ tests\pldev_test.cpp || exit /b 1
build\pldev_test.exe || exit /b 1
rem GH #298: incomplete-install check (root .asi, no Nioh3Engine.asi, no Mods\): fires on the old-updater layout, never on the full-install layout
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\install_check_test.exe /Fobuild\ptsh\ tests\install_check_test.cpp || exit /b 1
build\install_check_test.exe || exit /b 1
rem CharHelpWait (#170620): help loop on a fake job pool (phase-6 jobs once each, shallower jobs never taken) + site bytes vs the dump when present.
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\charhelp_test.exe /Fobuild\ptsh\ tests\charhelp_test.cpp || exit /b 1
build\charhelp_test.exe || exit /b 1
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\fgvo_test.exe /Fobuild\ptsh\ tests\fgvo_test.cpp || exit /b 1
build\fgvo_test.exe || exit /b 1
rem FgUiWait (#170894): Present CompositionFence wait value + vtable slot 15 call
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\fguiwait_test.exe /Fobuild\ptsh\ tests\fguiwait_test.cpp || exit /b 1
build\fguiwait_test.exe || exit /b 1
rem DPW: the first token of a frame before the wait for the last Present; WaitSpinUs / WG_Auto: a short check before a wait sleeps
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\presentorder_test.exe /Fobuild\ptsh\ tests\presentorder_test.cpp || exit /b 1
build\presentorder_test.exe || exit /b 1
%INC% cl /nologo /O2 /EHsc /std:c++17 /W4 /Febuild\waitspin_test.exe /Fobuild\ptsh\ tests\waitspin_test.cpp || exit /b 1
build\waitspin_test.exe || exit /b 1
rem FgSpinTrim (#189943): F1 frame-generation pacing margin controller
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\fgpace_test.exe /Fobuild\ptsh\ tests\fgpace_test.cpp || exit /b 1
build\fgpace_test.exe || exit /b 1
rem GridProbe/GridFast hook choice (#160086): GridFast = 1 hooks 0x4A2E00 without GridProbe.
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\gridplan_test.exe /Fobuild\ptsh\ tests\gridplan_test.cpp || exit /b 1
build\gridplan_test.exe || exit /b 1

rem GPU particle kernel twin selection and level bounds.
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\pso_ptcl_calc_test.exe /Fobuild\ptsh\ tests\pso_ptcl_calc_test.cpp || exit /b 1
build\pso_ptcl_calc_test.exe || exit /b 1

rem integrated or discrete GPU (perf/gpuclass.h), Windows and Proton values; --show reads the real adapters
if not exist build\gpucls mkdir build\gpucls
%INC% cl /nologo /EHsc /MT /std:c++17 /W4 /Febuild\gpuclass_test.exe /Fobuild\gpucls\ tests\gpuclass_test.cpp ..\perf\gpuclass.cpp || exit /b 1
build\gpuclass_test.exe || exit /b 1

rem VRS classification and command-list state regression tests (no game/device).
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\vrs_menu_test.exe /Fobuild\vrs_menu_test.obj tests\vrs_menu_test.cpp || exit /b 1
build\vrs_menu_test.exe || exit /b 1
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\vrs_selective_test.exe /Fobuild\vrs_selective_test.obj tests\vrs_selective_test.cpp d3dcompiler.lib || exit /b 1
build\vrs_selective_test.exe || exit /b 1
if not exist build\vrsc mkdir build\vrsc
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\vrs_ceiling_test.exe /Fobuild\vrsc\ tests\vrs_ceiling_test.cpp ..\perf\vrs_ceiling.cpp || exit /b 1
build\vrs_ceiling_test.exe || exit /b 1
%INC% cl /nologo /EHsc /O1 /std:c++17 /W4 /Febuild\vrs_light_test.exe /Fobuild\vrsc\ tests\vrs_light_test.cpp ..\perf\vrs_ceiling.cpp || exit /b 1
build\vrs_light_test.exe || exit /b 1
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\vrs_capture_test.exe /Fobuild\vrs_capture_test.obj tests\vrs_capture_test.cpp || exit /b 1
build\vrs_capture_test.exe || exit /b 1

%INC% ml64 /nologo /c /W3 /Fobuild\caves.obj src\caves.asm || exit /b 1
%INC% ml64 /nologo /c /W3 /Fobuild\wkgate.obj src\wkgate.asm || exit /b 1
%INC% ml64 /nologo /c /W3 /Fobuild\streamspin_caves.obj ..\perf\streamspin_caves.asm || exit /b 1
%INC% ml64 /nologo /c /W3 /Fobuild\kids_micro.obj ..\perf\kids_micro.asm || exit /b 1
%INC% ml64 /nologo /c /W3 /Fobuild\clothsolve_caves.obj ..\perf\clothsolve.asm || exit /b 1
%INC% ml64 /nologo /c /W3 /Fobuild\replaycuts_caves.obj ..\perf\replaycuts.asm || exit /b 1
%INC% ml64 /nologo /c /W3 /Fobuild\stagewait_caves.obj ..\perf\stagewait.asm || exit /b 1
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
rem RS display-reset result log ([Debug] ResetLog)
%INC% ml64 /nologo /c /W3 /Fobuild\pmode_caves.obj ..\perf\pmode.asm || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\drawprep.obj ..\perf\drawprep.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\meshflags.obj ..\perf\meshflags.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\dllmain.obj src\dllmain.cpp || exit /b 1
rem the fixes, one file per topic (mod\shared\ef_feature.h), and their ordered list
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_features.obj src\ef_features.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_patch.obj src\ef_patch.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_install.obj src\ef_install.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_fewcores.obj src\ef_fewcores.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_config.obj src\ef_config.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_context.obj src\ef_context.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_stats.obj src\ef_stats.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_live.obj src\ef_live.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_runtime.obj src\ef_runtime.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_start.obj src\ef_start.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_rowvalues.obj src\ef_rowvalues.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_game.obj src\ef_game.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_notices.obj src\ef_notices.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_guards.obj src\ef_guards.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_early.obj src\ef_early.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\bootwait.obj src\bootwait.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\vrr.obj ..\perf\vrr.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\framewaits.obj ..\perf\framewaits.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\fgopts.obj ..\perf\fgopts.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\jobwakes.obj ..\perf\jobwakes.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\kidswaits.obj ..\perf\kidswaits.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\presentwaits.obj ..\perf\presentwaits.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\loaderwaits.obj ..\perf\loaderwaits.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\cpucaves.obj ..\perf\cpucaves.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\padslots.obj ..\perf\padslots.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\objopt.obj ..\perf\objopt.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\clothsolve.obj ..\perf\clothsolve.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\replaycuts.obj ..\perf\replaycuts.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\stagewait.obj ..\perf\stagewait.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\latency.obj ..\perf\latency.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\haptics.obj ..\perf\haptics.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\wcmem.obj ..\perf\wcmem.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\dxbinstall.obj ..\perf\dxbinstall.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\sprtiming.obj ..\perf\sprtiming.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\samelookinstall.obj ..\perf\samelookinstall.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\resetlog.obj ..\crash_guards\resetlog.cpp || exit /b 1
rem patch-site primitives (PE walk, AOB scan, near alloc, rel32): patcher.cpp (rewrite M3 step 2)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\patcher.obj src\patcher.cpp || exit /b 1
rem Grva() pattern table for fixed game RVAs (gamerva.h / rvas.json; tools\gen_rvas.py)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\gamerva.obj src\gamerva.cpp || exit /b 1

rem what the startup popup and the menu say about Engine Fix
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\ef_status.obj src\ef_status.cpp || exit /b 1
rem Engine Fix as a client of the Present tool: its queue and per-frame code
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\ef_present.obj src\ef_present.cpp || exit /b 1
rem Engine Fix's own menu rows as a page section (ef_rows.h; tests\run_ef_rows_test.py)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_rows.obj src\ef_rows.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_rows_game.obj src\ef_rows_game.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_rows_cpu.obj src\ef_rows_cpu.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_rows_exp.obj src\ef_rows_exp.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_rows_fg.obj src\ef_rows_fg.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_fgstate.obj src\ef_fgstate.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_gameopt.obj src\ef_gameopt.cpp || exit /b 1
rem the game's display options in the menu: addresses out of its code, and when a press reaches it (no game)
%INC% cl /nologo /EHsc /std:c++17 /W4 /Febuild\ef_gameopt_test.exe /Fobuild\ef_gameopt_test.obj tests\ef_gameopt_test.cpp || exit /b 1
build\ef_gameopt_test.exe || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_rows_stats.obj src\ef_rows_stats.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_rows_gpu.obj src\ef_rows_gpu.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_rows_vrs.obj src\ef_rows_vrs.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ef_rows_catalog.obj src\ef_rows_catalog.cpp || exit /b 1
rem GPU barrier batching (notes\gpu-barriers.md; [GpuOpt] Barriers = 0 by default)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\gpuopt.obj ..\perf\gpuopt.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\gpuclass.obj ..\perf\gpuclass.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\gpuopt_barriers.obj ..\perf\gpuopt_barriers.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\gpuopt_trace.obj ..\perf\gpuopt_trace.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\gpuopt_status.obj ..\perf\gpuopt_status.cpp || exit /b 1
rem VRS ceiling unit (vrs_ceiling.cpp, rewrite M5 F6: [Perf] Vrs*, live tuning; gpuopt calls it from its slow path)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\vrs_ceiling.obj ..\perf\vrs_ceiling.cpp || exit /b 1
rem MemStats body is Nioh3Diagnostics.dll. [Profiler] MemStats = 0 stays.
rem CM per-draw constant buffers mirrored into VRAM (upmirror.cpp; [GpuOpt] CbvMirror = 0; notes\root-cause-vram-streaming.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\upmirror.obj ..\perf\upmirror.cpp || exit /b 1
rem FGS: GPU time per ECL call site ([Profiler] FgStamp = 0; #168393)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\fgstamp.obj ..\perf\fgstamp.cpp || exit /b 1
rem GPUProf body is Nioh3Diagnostics.dll. [Profiler] GPUProf = 0 stays. Hooks stay in gpuopt.
rem SP body is Nioh3Diagnostics.dll. [Profiler] SP = 0 stays. Measurement only, no game patch.
rem GI gather light-group probe / merge ([Debug] GIProbe = 0, [Patches] GIMerge = 0; notes\gi-highest-audit.md s6)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\gimerge.obj ..\perf\gimerge.cpp || exit /b 1
rem tile-mapping census / merge ([Profiler] TileStats = 0, [GpuOpt] TileBatch = 0; notes\gpu-tiles.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\tilestats.obj ..\perf\tilestats.cpp || exit /b 1
rem FileLinger body is Nioh3Diagnostics.dll. [Patches] FileLinger = 0 stays.
rem FnProbe body is Nioh3Diagnostics.dll. [Debug] FnProbe = 0 stays.
rem menu / UI cell-grid walk ([Debug] GridFast / GridProbe = 0; #642)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\gridfast.obj ..\perf\gridfast.cpp || exit /b 1
rem UQ: UI quad builder on a cached copy of its write-combined vertex buffer ([Patches] UQ = 1; #170805)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\uimirror.obj ..\perf\uimirror.cpp || exit /b 1
rem KeepRunningUnfocused: the game keeps reading pads while its window is inactive ([Debug] KeepRunningUnfocused = 0 by default)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\unfocused.obj ..\input\unfocused.cpp || exit /b 1
rem PadListGuard: a null link in the pad manager's list walks ends the walk instead of crashing ([General] PadListGuard = 1; GitHub #79 / #55)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\padguard.obj ..\crash_guards\padguard.cpp || exit /b 1
rem PadMapLock: key-config pad map rebuild and the per-frame pad walks share one lock ([General] PadMapLock = 1; GitHub #51 / #87 / #88)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\padmaplock.obj ..\input\padmaplock.cpp || exit /b 1
rem AiChainGuard: a boss AI chain list copy that runs into unreadable memory ends at the last readable row ([General] AiChainGuard = 1; GitHub #95 / #30)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\aichainguard.obj ..\fps120\aichainguard.cpp || exit /b 1
rem CharHelpWait stays here: Scheduler0 help-runs the character phase-6 jobs ([Perf] CharHelpWait = 0; #170620).
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\charhelp.obj ..\fps120\charhelp.cpp || exit /b 1
rem MotionGuard: missing or freed motion data in two game animation reads = "no motion data" instead of a crash ([General] MotionGuard = 1; GitHub #143 / #144)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\motionguard.obj ..\crash_guards\motionguard.cpp || exit /b 1
rem ResInfoGuard: a resource header whose sizes do not add up is rejected instead of a breakpoint ([General] ResInfoGuard = 1; GitHub #145)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\resinfoguard.obj ..\crash_guards\resinfoguard.cpp || exit /b 1
rem CoreGuard: a soul core item the game has no soul core data for is skipped in the shrine list instead of crashing (GitHub #307)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\coreguard.obj ..\crash_guards\coreguard.cpp || exit /b 1
rem ExitGuard: the process ends when the game has closed, before the game frees memory its render threads still use (hung process after closing)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\exitguard.obj src\exitguard.cpp || exit /b 1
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
rem BitFlipGuard: a std::map pointer with one wrong bit is repaired when the right one can be proven ([General] BitFlipGuard = 1)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\bitflipguard.obj src\bitflipguard.cpp || exit /b 1
rem UiNodeGuard: a null piece in a menu or HUD layout is left out for a frame instead of closing the game ([General] UiNodeGuard = 1)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\uinodeguard.obj src\uinodeguard.cpp || exit /b 1
rem GadgetListGuard: a missing part in a stage object's part list is passed over instead of closing the game ([General] GadgetListGuard = 1)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\gadgetlistguard.obj src\gadgetlistguard.cpp || exit /b 1
rem HoldKeyGap: a move key between two uneven frames is tested instead of skipped ([General] HoldKeyGap = 0; human #120716)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\holdkeygap.obj ..\input\holdkeygap.cpp || exit /b 1
rem SkipBootNotice ([Debug] SkipBootNotice, off by default)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\bootnotice.obj ..\loading\bootnotice.cpp || exit /b 1
rem PTS present-thread start guard (crash report #86) and LO (GF / W6 / RWb only while a level loads, [Patches] LoadOnlyCpuFixes)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\ptstart.obj ..\loading\ptstart.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\loadonly.obj ..\loading\loadonly.cpp || exit /b 1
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
rem SkipFx diagnostic skip list for the cost-vs-looks audit (skipfx.cpp; [Debug] SkipFx = 0; notes\cost-vs-looks.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\skipfx.obj ..\perf\skipfx.cpp || exit /b 1
rem SkipFx / XHALF stateless ini readers (skipfx_ini.cpp; psocfg.h reads IniWants; #159687)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\skipfx_ini.obj ..\perf\skipfx_ini.cpp || exit /b 1
rem LiveCtl body is Nioh3Diagnostics.dll. [Debug] LiveCtl = 0 stays. No game patch.
rem RB Resizable BAR check + one-time notice ([General] ReBarNotice = 1; notes\rebar-fix-v3.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\rebar.obj ..\perf\rebar.cpp || exit /b 1
rem SBM meshlet scene-buffer mirror ([GpuOpt] SceneBufMirror = 0, [Profiler] SceneBufProbe = 0; notes\rebar-fix-v3.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\scenemirror.obj ..\perf\scenemirror.cpp || exit /b 1
rem MPCS caves + the shader-file check they need (mpcskip.asm, mpcfile.cpp; notes\meshlet-frontend.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\mpcfile.obj ..\perf\mpcfile.cpp || exit /b 1
rem device hooks of CbvMirror / SceneBufMirror (mirrorhooks.cpp; on the device the Pso tool reports)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\mirrorhooks.obj ..\perf\mirrorhooks.cpp || exit /b 1
%INC% ml64 /nologo /c /W3 /Fobuild\mpcskip_caves.obj ..\perf\mpcskip.asm || exit /b 1
rem PM graphics-PSO lookup memo (psomemo.cpp; [Patches] PM = 0; notes\cpu-bound-midrange.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\psomemo.obj ..\perf\psomemo.cpp || exit /b 1
rem KL kick limit (kicklimit.cpp; [Tuning] KL_Div = 0; notes\renderer\backend.md)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\kicklimit.obj ..\perf\kicklimit.cpp || exit /b 1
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
rem [Latency] FrameWarp (Mode A FG-off + Mode B FSR FG-on presentCallback): offline math/ring/predictor unit test + release obj
if not exist build\fwt mkdir build\fwt
%INC% cl /nologo /EHsc /std:c++17 /W4 /D_CRT_SECURE_NO_WARNINGS /Febuild\fwarp_test.exe /Fobuild\fwt\ tests\fwarp_test.cpp || exit /b 1
build\fwarp_test.exe || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\fwarp.obj ..\perf\fwarp.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\fwarp_pose.obj ..\perf\fwarp_pose.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\fwarp_prepare.obj ..\perf\fwarp_prepare.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\fwarp_shaders.obj ..\perf\fwarp_shaders.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\fwarp_fgoff.obj ..\perf\fwarp_fgoff.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\fwarp_fgcopy.obj ..\perf\fwarp_fgcopy.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\fwarp_fgdraw.obj ..\perf\fwarp_fgdraw.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\fwarp_stats.obj ..\perf\fwarp_stats.cpp || exit /b 1
rem [Latency] MaxFrameLatency (max_latency.h; tests\run_max_latency_test.py)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\max_latency.obj src\max_latency.cpp || exit /b 1
rem #185936 few-cores gate for AX/PD (+AW); LW2 ungated #189733
%INC% cl /nologo /EHsc /std:c++17 /W4 /D_CRT_SECURE_NO_WARNINGS /Febuild\fewcores_test.exe /Fobuild\ tests\fewcores_test.cpp || exit /b 1
build\fewcores_test.exe || exit /b 1
rem #anybuild: every SitesOk-gated feature: its fixed addresses (rvas.json used_in) unique on 3.00.02 + 3.00.01, wildcards displacement-only (skips without the dumps)
where py >nul 2>nul && py -I tests\test_anybuild_sites.py || exit /b 1
rem #anybuild boot sites P12 / WC / AS0, groups W6 / W6W / M2S / GP, PTS context: unique on 3.00.02 + 3.00.01, original bytes, displacement-only wildcards
where py >nul 2>nul && py -I tests\test_anybuild_boot_patterns.py || exit /b 1
rem #292 previous-session log name + report section header (common/logprev_calc.h)
if not exist build\hbt mkdir build\hbt
%INC% cl /nologo /Od /EHsc /std:c++17 /W4 /UNDEBUG /Febuild\logprev_test.exe /Fobuild\hbt\ tests\logprev_test.cpp || exit /b 1
build\logprev_test.exe || exit /b 1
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
rem version resource: CompanyName marks our mods for crashblame (#94704)
%INC% rc /nologo /fo build\nioh3_version.res ..\shared\nioh3_version.rc || exit /b 1
rem the Reports tool's service as Engine Fix uses it
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\reports_client.obj ..\common\reports_client.cpp || exit /b 1
rem v1.9.17-v1.9.19 CPU/GPU wins + particle counters (poolopt, dxb_pack, gpu_uploadheap, vfxlatch)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\poolopt.obj ..\perf\poolopt.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\dxb_pack.obj ..\perf\dxb_pack.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\dxb_batches.obj ..\perf\dxb_batches.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\gpu_uploadheap.obj ..\perf\gpu_uploadheap.cpp || exit /b 1
rem GH #373: which step of the game's start gave up ("Failed to initialize."), and the requests that failed before it
%INC% cl /nologo /EHsc /std:c++17 /W4 /WX /Febuild\startwatch_test.exe /Fobuild\ tests\startwatch_test.cpp || exit /b 1
build\startwatch_test.exe || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\startwatch.obj ..\perf\startwatch.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\vfxlatch.obj ..\perf\vfxlatch.cpp || exit /b 1
rem Shrine launcher mid-game live-reload watcher (named event + .shrine-reload file fallback; no game)
%INC% cl /nologo /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /Febuild\shrine_live_test.exe /Fobuild\ptsh\ tests\shrine_live_test.cpp || exit /b 1
build\shrine_live_test.exe || exit /b 1
rem what a profiler may read (Probe tool feed, diag_feed.cpp)
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\diag_feed.obj src\diag_feed.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\pso_client.obj ..\perf\pso_client.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\pso_ptcl.obj ..\perf\pso_ptcl.cpp || exit /b 1
%INC% cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\vrs_capture.obj ..\perf\vrs_capture.cpp || exit /b 1
%INC% link /nologo /DLL /RELEASE /OUT:bin\Nioh3EngineFix.asi /PDB:build\Nioh3EngineFix.pdb /DEBUG:FULL /OPT:REF /OPT:ICF ^
   /DYNAMICBASE /NXCOMPAT /MACHINE:X64 ^
   /MERGE:schedbss=.data /MERGE:drgdata=.data /MERGE:dpdata=.data /MERGE:pmdata=.data ^
   /MERGE:asdata=.data /MERGE:mpdata=.data /MERGE:expdata=.data /MERGE:latdata=.data /MERGE:wsdata=.data ^
   /MERGE:wldata=.data /MERGE:pfdata=.data /MERGE:sprdata=.data /MERGE:xdata=.data /MERGE:gldata=.data ^
   /MERGE:bpodata=.data /MERGE:fgdata=.data /MERGE:fwpdata=.data /MERGE:hvdata=.data /MERGE:scheddata=.data ^
   /MERGE:ssdata=.data /MERGE:kmdata=.data ^
 build\bitflipguard.obj build\uinodeguard.obj build\gadgetlistguard.obj build\ef_gameopt.obj build\ef_present.obj build\ef_patch.obj build\ef_config.obj build\ef_context.obj build\ef_stats.obj build\ef_live.obj build\wcmem.obj build\dxbinstall.obj build\sprtiming.obj build\samelookinstall.obj build\resetlog.obj build\pso_client.obj build\pso_ptcl.obj build\vrs_capture.obj build\uimirror.obj build\gamerva.obj build\nioh3_version.res build\reports_client.obj build\bootnotice.obj build\padguard.obj build\padmaplock.obj build\aichainguard.obj build\charhelp.obj build\motionguard.obj build\resinfoguard.obj build\coreguard.obj build\exitguard.obj build\bannerguard.obj build\hidpoll.obj build\assertguard.obj build\holdkeygap.obj build\tilestats.obj build\dllmain.obj build\gridfast.obj build\kicklimit.obj build\vfxlatch.obj build\bootwait.obj build\ef_start.obj build\ef_rowvalues.obj build\ef_game.obj build\ef_early.obj build\ef_guards.obj build\ef_notices.obj build\ef_fewcores.obj build\ef_install.obj build\ef_features.obj build\vrr.obj build\framewaits.obj build\fgopts.obj build\jobwakes.obj build\kidswaits.obj build\presentwaits.obj build\loaderwaits.obj build\cpucaves.obj build\padslots.obj build\objopt.obj build\stagewait.obj build\stagewait_caves.obj build\clothsolve.obj build\clothsolve_caves.obj build\replaycuts.obj build\replaycuts_caves.obj build\latency.obj build\haptics.obj build\diag_feed.obj build\mpcfile.obj build\mirrorhooks.obj build\ptstart.obj build\loadonly.obj build\patcher.obj build\ef_runtime.obj build\ef_rows_cpu.obj build\ef_rows_fg.obj build\ef_rows_stats.obj build\ef_rows_exp.obj build\ef_rows_gpu.obj build\ef_rows_vrs.obj build\ef_rows.obj build\ef_rows_game.obj build\gpuopt.obj build\gpuclass.obj build\vrs_ceiling.obj build\gimerge.obj build\skipfx.obj build\skipfx_ini.obj build\fgstamp.obj build\psojournal.obj build\psojournal_ser.obj build\psojournal_file.obj build\psojournal_pl.obj build\psojournal_prewarm.obj build\psojournal_bootlist.obj build\upmirror.obj build\rebar.obj build\scenemirror.obj build\drawprep.obj build\meshflags.obj build\drawprep_caves.obj build\pmode_caves.obj build\asyncslots.obj build\asyncslots_caves.obj build\psomemo.obj build\cbvupload.obj build\cbvstage.obj build\samelook.obj build\samelook_caves.obj build\extraperf.obj build\extraperf_install.obj build\extraperf_caves.obj build\mpcskip_caves.obj build\caves.obj build\streamspin_caves.obj build\kids_micro.obj build\poolopt.obj build\dxb_pack.obj build\gpu_uploadheap.obj build\startwatch.obj build\fwarp.obj build\gpuopt_thunks.obj build\devresetguard.obj build\devresetguard_caves.obj build\wkgate.obj build\unfocused.obj build\ef_status.obj build\max_latency.obj build\ef_fgstate.obj build\ef_rows_catalog.obj build\gpuopt_barriers.obj build\gpuopt_trace.obj build\gpuopt_status.obj build\dxb_batches.obj build\fwarp_pose.obj build\fwarp_prepare.obj build\fwarp_shaders.obj build\fwarp_fgoff.obj build\fwarp_fgcopy.obj build\fwarp_fgdraw.obj build\fwarp_stats.obj kernel32.lib user32.lib shell32.lib winhttp.lib advapi32.lib bcrypt.lib version.lib || exit /b 1
copy /y Nioh3EngineFix.ini bin\ >nul || exit /b 1
echo built %~dp0bin\Nioh3EngineFix.asi
endlocal
