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
cl /nologo /EHsc /std:c++17 /W4 /Febuild\hud_patterns_test.exe /Fobuild\hud_patterns_test.obj tests\hud_patterns_test.cpp || exit /b 1
if defined NIOH3_HUD_DUMP (
    build\hud_patterns_test.exe "%NIOH3_HUD_DUMP%" || exit /b 1
) else (
    build\hud_patterns_test.exe || exit /b 1
)

rem Preset startup persistence and VRS independence (no game/device).
cl /nologo /EHsc /std:c++17 /W4 /Febuild\extraperf_menu_test.exe /Fobuild\extraperf_menu_test.obj tests\extraperf_menu_test.cpp || exit /b 1
build\extraperf_menu_test.exe || exit /b 1

rem #194017 [Look] color filter: settings/preset/macro checks + DXBC patch refusals (no game/GPU; regression #194439).
cl /nologo /Od /EHsc /std:c++17 /W4 /Febuild\colorgrade_test.exe /Fobuild\colorgrade_test.obj tests\colorgrade_test.cpp || exit /b 1
build\colorgrade_test.exe >build\colorgrade_test.txt || (type build\colorgrade_test.txt & exit /b 1)
cl /nologo /Od /EHsc /std:c++17 /W4 /Febuild\dxbcpatch_test.exe /Fobuild\dxbcpatch_test.obj tests\dxbcpatch_test.cpp || exit /b 1
build\dxbcpatch_test.exe || exit /b 1

rem Report/update/save links open via Explorer without SteamAppId (Steam 'Game already running' after quit; no game).
cl /nologo /EHsc /std:c++17 /W4 /Febuild\shellopen_test.exe /Fobuild\shellopen_test.obj tests\shellopen_test.cpp || exit /b 1
build\shellopen_test.exe || exit /b 1

rem #155425 stale-ini fix: missing [Patches] keys read as shipped, one-time CpuFixDefaultV flip of stale 0s (no game/device).
if not exist build\ptsh mkdir build\ptsh
cl /nologo /EHsc /std:c++17 /W4 /Febuild\stale_ini_migrate_test.exe /Fobuild\ptsh\ tests\stale_ini_migrate_test.cpp || exit /b 1
build\stale_ini_migrate_test.exe "%~dp0." || exit /b 1
rem #169145 R1/L1OnWine/FGOnWine auto (-1): Windows resolves all three to the old 0, Wine to 1; SpinCutDefaultV flip (no game).
cl /nologo /EHsc /std:c++17 /W4 /Febuild\spincut_auto_test.exe /Fobuild\ptsh\ tests\spincut_auto_test.cpp || exit /b 1
build\spincut_auto_test.exe "%~dp0." || exit /b 1
rem #169686 DS adaptive sleep: sleeps only when the wait beats the learned timer overshoot (model + real timer, no game).
cl /nologo /EHsc /std:c++17 /W4 /Febuild\dswake_test.exe /Fobuild\ptsh\ tests\dswake_test.cpp || exit /b 1
build\dswake_test.exe || exit /b 1

rem PTS present-thread start guard (crash report #86): stock race crashes, guarded thread waits (no game/device).
rem objs go to build\ptsh\ so tests that link build\*.obj do not pick up the harness main (#105462)
if not exist build\ptsh mkdir build\ptsh
cl /nologo /EHsc /std:c++17 /W4 /Febuild\ptstart_harness.exe /Fobuild\ptsh\ tests\ptstart_harness.cpp src\ptstart.cpp || exit /b 1
build\ptstart_harness.exe || exit /b 1

rem AiTimer120 (half-rate AI step timers count real time at the 120 fps cap): thunks run in the game's value code (no game).
cl /nologo /EHsc /std:c++17 /W4 /Febuild\aitimer120_test.exe /Fobuild\ptsh\ tests\aitimer120_test.cpp || exit /b 1
build\aitimer120_test.exe || exit /b 1
rem AiLog (GH #256): AI decision log line choice, budget and text (no game).
cl /nologo /EHsc /std:c++17 /W4 /Febuild\ailog_test.exe /Fobuild\ptsh\ tests\ailog_test.cpp || exit /b 1
build\ailog_test.exe || exit /b 1
rem GroupTimer120 (Groupthink timer count per real time at the 120 fps cap): stock values at full speed, 60 counts/s at any fps, thunk run in the game's value code (no game).
cl /nologo /EHsc /std:c++17 /W4 /Febuild\groupthink120_test.exe /Fobuild\ptsh\ tests\groupthink120_test.cpp || exit /b 1
build\groupthink120_test.exe || exit /b 1
rem CharHelpWait (#170620): help loop on a fake job pool (phase-6 jobs once each, shallower jobs never taken) + site bytes vs the dump when present.
cl /nologo /EHsc /std:c++17 /W4 /Febuild\charhelp_test.exe /Fobuild\ptsh\ tests\charhelp_test.cpp || exit /b 1
build\charhelp_test.exe || exit /b 1
cl /nologo /EHsc /std:c++17 /W4 /Febuild\help_wrap_test.exe /Fobuild\ptsh\ tests\help_wrap_test.cpp || exit /b 1
build\help_wrap_test.exe || exit /b 1
cl /nologo /EHsc /std:c++17 /W4 /Febuild\fullrate120_test.exe /Fobuild\ptsh\ tests\fullrate120_test.cpp || exit /b 1
build\fullrate120_test.exe || exit /b 1
cl /nologo /EHsc /std:c++17 /W4 /Febuild\fgvo_test.exe /Fobuild\ptsh\ tests\fgvo_test.cpp || exit /b 1
build\fgvo_test.exe || exit /b 1
rem FgUiWait (#170894): Present CompositionFence wait value + vtable slot 15 call
cl /nologo /EHsc /std:c++17 /W4 /Febuild\fguiwait_test.exe /Fobuild\ptsh\ tests\fguiwait_test.cpp || exit /b 1
build\fguiwait_test.exe || exit /b 1
rem FgSpinTrim (#189943): F1 frame-generation pacing margin controller
cl /nologo /EHsc /std:c++17 /W4 /Febuild\fgpace_test.exe /Fobuild\ptsh\ tests\fgpace_test.cpp || exit /b 1
build\fgpace_test.exe || exit /b 1
rem InputHistCache (#189943): input history panel quads replayed only while the Layout key is unchanged
cl /nologo /EHsc /std:c++17 /W4 /Isrc /Febuild\inputhist_cache_test.exe /Fobuild\ptsh\ tests\inputhist_cache_test.cpp || exit /b 1
build\inputhist_cache_test.exe || exit /b 1
rem GridProbe/GridFast hook choice (#160086): GridFast = 1 hooks 0x4A2E00 without GridProbe.
cl /nologo /EHsc /std:c++17 /W4 /Febuild\gridplan_test.exe /Fobuild\ptsh\ tests\gridplan_test.cpp || exit /b 1
build\gridplan_test.exe || exit /b 1
rem ShaderFiles swap / keep / restore rules on a fake game folder (#165259)
cl /nologo /EHsc /std:c++17 /W4 /Febuild\shaderfile_test.exe /Fobuild\ptsh\ tests\shaderfile_test.cpp src\shaderfile.cpp || exit /b 1
build\shaderfile_test.exe || exit /b 1

rem VRS classification and command-list state regression tests (no game/device).
cl /nologo /EHsc /std:c++17 /W4 /Febuild\vrs_menu_test.exe /Fobuild\vrs_menu_test.obj tests\vrs_menu_test.cpp || exit /b 1
build\vrs_menu_test.exe || exit /b 1
cl /nologo /EHsc /std:c++17 /W4 /Febuild\vrs_selective_test.exe /Fobuild\vrs_selective_test.obj tests\vrs_selective_test.cpp d3dcompiler.lib || exit /b 1
build\vrs_selective_test.exe || exit /b 1
cl /nologo /EHsc /std:c++17 /W4 /Febuild\vrs_ceiling_test.exe /Fobuild\vrs_ceiling_test.obj tests\vrs_ceiling_test.cpp || exit /b 1
build\vrs_ceiling_test.exe || exit /b 1
rem GH #138 hook-loop breaker: a DXGI function detoured back into the loop must not recurse forever
cl /nologo /EHsc /std:c++17 /W4 /Febuild\loop_breaker_test.exe /Fobuild\loop_breaker_test.obj tests\loop_breaker_test.cpp || exit /b 1
build\loop_breaker_test.exe || exit /b 1
cl /nologo /EHsc /std:c++17 /W4 /Febuild\vrs_capture_test.exe /Fobuild\vrs_capture_test.obj tests\vrs_capture_test.cpp || exit /b 1
build\vrs_capture_test.exe || exit /b 1

ml64 /nologo /c /W3 /Fobuild\caves.obj src\caves.asm || exit /b 1
ml64 /nologo /c /W3 /Fobuild\streamspin_caves.obj src\streamspin_caves.asm || exit /b 1
ml64 /nologo /c /W3 /Fobuild\kids_micro.obj src\kids_micro.asm || exit /b 1
ml64 /nologo /c /W3 /Fobuild\wkgate.obj src\wkgate.asm || exit /b 1
rem #188697 SPF/CP look-ahead caves must not fault on a freed look-ahead object (6:50 pm 12-12 crash)
if not exist build\pfc mkdir build\pfc
ml64 /nologo /c /W3 /Fobuild\pfc\pfcave_shim.obj tests\pfcave_shim.asm || exit /b 1
cl /nologo /EHsc /std:c++17 /W4 /Febuild\pfcave_test.exe /Fobuild\pfc\ tests\pfcave_test.cpp build\caves.obj build\pfc\pfcave_shim.obj || exit /b 1
build\pfcave_test.exe || exit /b 1
rem GPU barrier batching (gpuopt.cpp): per-slot command-list thunks
ml64 /nologo /c /W3 /Fobuild\gpuopt_thunks.obj src\gpuopt_thunks.asm || exit /b 1
rem DQ / P1E7 caves (drawprep.cpp; [Patches] DQ = P1E7 = 0; notes\remaining-work.md 2.5)
ml64 /nologo /c /W3 /Fobuild\drawprep_caves.obj src\drawprep.asm || exit /b 1
rem #194914: drawprep::Start on another game build (Grva 0 / a moved loop) never writes over the PE header or resumes into it
cl /nologo /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /Febuild\drawprep_unknown_build_test.exe /Fobuild\ptsh\ ^
   tests\drawprep_unknown_build_test.cpp build\drawprep_caves.obj /link kernel32.lib || exit /b 1
build\drawprep_unknown_build_test.exe || exit /b 1
rem AS async-slot producer caves (asyncslots.cpp; [Patches] AS = 0; notes\gpu-async-wins.md)
ml64 /nologo /c /W3 /Fobuild\asyncslots_caves.obj src\asyncslots.asm || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\asyncslots.obj src\asyncslots.cpp || exit /b 1
rem JT job-timing probe caves (jt.cpp; [Profiler] JT = 0; notes\gq-jt-probes.md)
ml64 /nologo /c /W3 /Fobuild\jt_caves.obj src\jt.asm || exit /b 1
rem PM SyncInterval writer probes (pmode.cpp; [Debug] PresentModeLog = 1; notes\vrr-present.md)
ml64 /nologo /c /W3 /Fobuild\pmode_caves.obj src\pmode.asm || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\jt.obj src\jt.cpp || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\drawprep.obj src\drawprep.cpp || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\meshflags.obj src\meshflags.cpp || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\dllmain.obj src\dllmain.cpp || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\updatecheck.obj src\updatecheck.cpp || exit /b 1
rem Grva() pattern table for fixed game RVAs (gamerva.h / rvas.json; tools\gen_rvas.py)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\gamerva.obj src\gamerva.cpp || exit /b 1

rem in-game overlay (d3d12.dll / dxgi.dll are loaded at run time - no import dependency)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\osd.obj src\osd.cpp || exit /b 1
rem Opt-in bounded DXGI diagnostics
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\dxgidiag.obj src\dxgidiag.cpp || exit /b 1
rem HitchLog: one line per game-thread frame gap over HitchLogMs ([Debug] HitchLog = 1, measurement only)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\hitchlog.obj src\hitchlog.cpp || exit /b 1
rem mod menu (xinput / dinput8 are loaded at run time too)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\menu.obj src\menu.cpp || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\savefiles.obj src\savefiles.cpp || exit /b 1
rem native save library (savelib.cpp): Saves page operations without Python (works under Wine/Proton)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\savelib.obj src\savelib.cpp || exit /b 1
rem GPU barrier batching (notes\gpu-barriers.md; [GpuOpt] Barriers = 0 by default)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\gpuopt.obj src\gpuopt.cpp || exit /b 1
rem memory line ([Profiler] MemStats = 0 by default)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\memstats.obj src\memstats.cpp || exit /b 1
rem CM per-draw constant buffers mirrored into VRAM (upmirror.cpp; [GpuOpt] CbvMirror = 0; notes\root-cause-vram-streaming.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\upmirror.obj src\upmirror.cpp || exit /b 1
rem FGS: GPU time per ECL call site ([Profiler] FgStamp = 0; #168393)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\fgstamp.obj src\fgstamp.cpp || exit /b 1
rem GPU pass profiler ([Profiler] GPUProf = 0 by default)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\gpuprof.obj src\gpuprof.cpp || exit /b 1
rem sampling profiler ([Profiler] SP = 0 by default; measurement only)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\sp.obj src\sp.cpp || exit /b 1
rem PSO bytecode swap / shader dump ([ShaderSwap] Enabled = 0 by default; notes\gpu-post-exe.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\psoswap.obj src\psoswap.cpp || exit /b 1
rem GI gather light-group probe / merge ([Debug] GIProbe = 0, [Patches] GIMerge = 0; notes\gi-highest-audit.md s6)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\gimerge.obj src\gimerge.cpp || exit /b 1
rem tile-mapping census / merge ([Profiler] TileStats = 0, [GpuOpt] TileBatch = 0; notes\gpu-tiles.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\tilestats.obj src\tilestats.cpp || exit /b 1
rem load-memory sweeper ([Memory] LM = 0 by default; notes\load-memory.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\loadmem.obj src\loadmem.cpp || exit /b 1
rem per-load measurement ([Profiler] LoadStats = 0 by default; notes\loading.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\loadstats.obj src\loadstats.cpp || exit /b 1
rem Inflate: libdeflate for the 16 KiB zlib chunks ([Patches] Inflate = 0; #108787). Vendored decompressor (MIT,
rem third_party\libdeflate\LICENSE), C11; objs in build\libdeflate\ so tests that link build\*.obj do not pick them up.
if not exist build\libdeflate mkdir build\libdeflate
cl /nologo /c /O2 /MT /GS /Gy /Gw /std:c11 /W3 /DNDEBUG /Fobuild\libdeflate\ ^
   third_party\libdeflate\lib\deflate_decompress.c third_party\libdeflate\lib\zlib_decompress.c ^
   third_party\libdeflate\lib\adler32.c third_party\libdeflate\lib\utils.c third_party\libdeflate\lib\x86\cpu_features.c || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\zinflate.obj src\zinflate.cpp || exit /b 1
rem FileLinger: keep released archive handles open ([Patches] FileLinger = 0; notes\streaming-guard-117226.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\fhlinger.obj src\fhlinger.cpp || exit /b 1
rem FnProbe: live function probe ([Debug] FnProbe = 0 by default; notes\remaining-work.md 10.1)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\fnprobe.obj src\fnprobe.cpp || exit /b 1
rem OSS probe: Octree split / stream-in pump / save snapshot timers ([Debug] OctreeProbe/StreamPumpProbe/SaveSnapProbe = 0; #152382)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\ossprobe.obj src\ossprobe.cpp || exit /b 1
ml64 /nologo /c /W3 /Fobuild\ossprobe_thunks.obj src\ossprobe.asm || exit /b 1
rem UQ UiQuadMirror: UI quad builder on a cached copy of its write-combined vertex buffer ([Debug] UiQuadMirror = 0; #170805)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\uimirror.obj src\uimirror.cpp || exit /b 1
rem PadLatency: controller input -> Present / GPU-done latency ([Debug] PadLatency = 0 by default; notes\pad-latency.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\padlat.obj src\padlat.cpp || exit /b 1
rem Tour: automatic stage / point tour, saves blocked ([Debug] Tour = 0 by default; notes\tour-mode.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\tour.obj src\tour.cpp || exit /b 1
rem VirtualPad / KeepRunningUnfocused: pipe-driven test input, no OS input ([Debug] VirtualPad = KeepRunningUnfocused = 0; notes\virtual-input.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\vpad.obj src\vpad.cpp || exit /b 1
rem skip the post-load "press to continue" tip page ([General] AutoContinueLoad = 0 by default; notes\auto-continue-load.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\autocont.obj src\autocont.cpp || exit /b 1
rem PadListGuard: a null link in the pad manager's list walks ends the walk instead of crashing ([General] PadListGuard = 1; GitHub #79 / #55)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\padguard.obj src\padguard.cpp || exit /b 1
rem SonyPad: a PlayStation pad read through the game's HID path is hidden from the game while the mod menu is open (GitHub #223)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\sonypad.obj src\sonypad.cpp || exit /b 1
rem PadMapLock: key-config pad map rebuild and the per-frame pad walks share one lock ([General] PadMapLock = 1; GitHub #51 / #87 / #88)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\padmaplock.obj src\padmaplock.cpp || exit /b 1
rem AiChainGuard: a boss AI chain list copy that runs into unreadable memory ends at the last readable row ([General] AiChainGuard = 1; GitHub #95 / #30)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\aichainguard.obj src\aichainguard.cpp || exit /b 1
rem AiTimer120: six AI cooldown timers in the 120 fps half-rate AI step count the step's real time ([General] AiTimer120 = 1; FPS1 #152338)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\aitimer120.obj src\aitimer120.cpp || exit /b 1
rem GroupTimer120: enemy group-AI timers (Groupthink::GetNumberToBeAddedToTimerByFPS) count real time, not frames ([General] GroupTimer120 = 1; FPS1 #152425)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\groupthink120.obj src\groupthink120.cpp || exit /b 1
rem CharHelpWait: Scheduler0 help-runs the character phase-6 jobs at the 90CA90 join ([Perf] CharHelpWait = 0; #170620)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\charhelp.obj src\charhelp.cpp || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\fullrate120.obj src\fullrate120.cpp || exit /b 1
rem MotionGuard: missing or freed motion data in two game animation reads = "no motion data" instead of a crash ([General] MotionGuard = 1; GitHub #143 / #144)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\motionguard.obj src\motionguard.cpp || exit /b 1
rem ResInfoGuard: a resource header whose sizes do not add up is rejected instead of a breakpoint ([General] ResInfoGuard = 1; GitHub #145)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\resinfoguard.obj src\resinfoguard.cpp || exit /b 1
rem BannerGuard: an area-name banner closed by a pause while it starts skips its text instead of crashing ([General] BannerGuard = 1; GitHub #213)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\bannerguard.obj src\bannerguard.cpp || exit /b 1
rem DeviceResetGuard: a failed display reset (VSync / Frame Generation change) is retried while frames are held ([General] DeviceResetGuard = 1; GitHub #215)
ml64 /nologo /c /W3 /Fobuild\devresetguard_caves.obj src\devresetguard.asm || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\devresetguard.obj src\devresetguard.cpp || exit /b 1
rem AssertGuard: a game assert logs its message and the game continues instead of closing on its debug break ([General] AssertGuard = 1; GitHub #153)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\assertguard.obj src\assertguard.cpp || exit /b 1
rem HoldKeyGap: a move key between two uneven frames is tested instead of skipped ([General] HoldKeyGap = 0; human #120716)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\holdkeygap.obj src\holdkeygap.cpp || exit /b 1
rem SkipBootNotice ([Debug] SkipBootNotice = -1: on only in Tour / VirtualPad sessions; notes\autosave-notice.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\bootnotice.obj src\bootnotice.cpp || exit /b 1
rem RP read probe + EP event pool ([Profiler] ReadProbe = 0, [Patches] EP = 0; notes\loading-ally-fixed.md 8)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\readprobe.obj src\readprobe.cpp || exit /b 1
rem LO loads-only gating of GF/W6/RWb ([Patches] LoadOnlyCpuFixes = 0; notes\loading-ally-fixed.md 8.5)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\loadonly.obj src\loadonly.cpp || exit /b 1
rem PF trace prefetch ([Patches] PF = 0; notes\loading-ally-fixed.md 8.8)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\prefetch.obj src\prefetch.cpp || exit /b 1
rem RC read cache / AQ async archive reads / TSY / SH ([Patches] RC = AQ = TSY = SH = 0; notes\loading-ally-fixed.md 8.7)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\readfix.obj src\readfix.cpp || exit /b 1
rem PTS present-thread start guard ([Patches] PTS = 1; crash report #86)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\ptstart.obj src\ptstart.cpp || exit /b 1
rem PJ PSO journal + title-screen prewarm ([Patches] PJ = 0; notes\stutter.md 3.1)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\psojournal.obj src\psojournal.cpp || exit /b 1
rem present mode log + [Latency] VrrPresent (notes\vrr-present.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\pmode.obj src\pmode.cpp || exit /b 1
rem SkipFx diagnostic skip list for the cost-vs-looks audit (skipfx.cpp; [Debug] SkipFx = 0; notes\cost-vs-looks.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\skipfx.obj src\skipfx.cpp || exit /b 1
rem SkipFx / XHALF stateless ini readers (skipfx_ini.cpp; psoswap reads IniWants; #159687)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\skipfx_ini.obj src\skipfx_ini.cpp || exit /b 1
rem LiveCtl one-launch A/B control file (livectl.cpp; [Debug] LiveCtl = 0; notes\fast-testing.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\livectl.obj src\livectl.cpp || exit /b 1
rem RB Resizable BAR check + one-time notice ([General] ReBarNotice = 1; notes\rebar-fix-v3.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\rebar.obj src\rebar.cpp || exit /b 1
rem SBM meshlet scene-buffer mirror ([GpuOpt] SceneBufMirror = 0, [Profiler] SceneBufProbe = 0; notes\rebar-fix-v3.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\scenemirror.obj src\scenemirror.cpp || exit /b 1
rem DSC DrawSubmit counter (dsubcount.cpp, [Profiler] DrawSubmitCount = 0; #169579)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\dsubcount.obj src\dsubcount.cpp || exit /b 1
rem MLP meshlet probe CPU half + MpcCheck self-check + MPCS caves (mlprobe.cpp / mpccheck.cpp / mpcskip.asm; notes\meshlet-frontend.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\mlprobe.obj src\mlprobe.cpp || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\mpccheck.obj src\mpccheck.cpp || exit /b 1
ml64 /nologo /c /W3 /Fobuild\mpcskip_caves.obj src\mpcskip.asm || exit /b 1
rem TR timer-resolution hold (timerres.cpp; [Patches] TR = 0; notes\game-logic-audit.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\timerres.obj src\timerres.cpp || exit /b 1
rem TSTATE census + RTP render-thread priority (thrsched.cpp; [Profiler] ThreadState = 0, [Patches] RTP = 0; notes\cpu-bound-midrange.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\thrsched.obj src\thrsched.cpp || exit /b 1
rem PM graphics-PSO lookup memo (psomemo.cpp; [Patches] PM = 0; notes\cpu-bound-midrange.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\psomemo.obj src\psomemo.cpp || exit /b 1
rem BKS back-end census + KL kick limit (bkstats.cpp; [Profiler] Backend = 0, [Tuning] KL_Div = 0; notes\renderer\backend.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\bkstats.obj src\bkstats.cpp || exit /b 1
cl /nologo /EHsc /std:c++17 /W4 /D_CRT_SECURE_NO_WARNINGS /Febuild\vfxstats_test.exe /Fobuild\ tests\vfxstats_test.cpp || exit /b 1
build\vfxstats_test.exe || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\vfxstats.obj src\vfxstats.cpp || exit /b 1
rem render-node timer (rnt.cpp; [Profiler] NodeTimer = 0, F11 arms; notes\node-timer-33584.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\rnt.obj src\rnt.cpp || exit /b 1
rem FO frame overlap (frameoverlap.cpp; [GpuOpt] FrameOverlap = 0; notes\renderer\frame-overlap.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\frameoverlap.obj src\frameoverlap.cpp || exit /b 1
rem RPF replay-thread profiler (replayprof.cpp / .asm; [Profiler] ReplayProf = 0; notes\renderer\replay-profile.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\replayprof.obj src\replayprof.cpp || exit /b 1
ml64 /nologo /c /W3 /Fobuild\replayprof_thunks.obj src\replayprof.asm || exit /b 1
rem CBU per-draw constant uploads (cbvupload.cpp; [Patches] CBS / CBN / CBT = 0; notes\renderer\cbv-upload.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\cbvupload.obj src\cbvupload.cpp || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\cbvstage.obj src\cbvstage.cpp || exit /b 1
rem same-look package: VSMA + update-rate knobs LPVR / SKYR / FOGT / CLDR (samelook.cpp / .asm; all default off; notes\same-look-package.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\samelook.obj src\samelook.cpp || exit /b 1
ml64 /nologo /c /W3 /Fobuild\samelook_caves.obj src\samelook.asm || exit /b 1
rem Extra performance (changes the look): XCLD XFOG XGI XSHD XSHF XLOD XTER XPRT XAO XPOST (extraperf.cpp / .asm; [ExtraPerf]; notes\extra-performance-settings.md)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\extraperf.obj src\extraperf.cpp || exit /b 1
ml64 /nologo /c /W3 /Fobuild\extraperf_caves.obj src\extraperf.asm || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\crashreport.obj src\crashreport.cpp || exit /b 1
rem #64882 menu Report box sender (reportsend.cpp: POST /api/report, scrub, local copy in Nioh3Reports)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\reportsend.obj src\reportsend.cpp || exit /b 1
rem #97638 performance snapshot for player reports and crash records (perfsnap.cpp; fed by osd's Present hook) + its unit test
rem   (test first: its /Fobuild\ objects are then replaced by the release perfsnap.obj below)
cl /nologo /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /Febuild\perfsnap_test.exe /Fobuild\ tests\perfsnap_test.cpp src\perfsnap.cpp || exit /b 1
build\perfsnap_test.exe build\perfsnap_sample.json build\perfsnap_sample.txt >nul || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\perfsnap.obj src\perfsnap.cpp || exit /b 1
rem [Latency] FrameWarp (Mode A FG-off + Mode B FSR FG-on presentCallback): offline math/ring/predictor unit test + release obj
if not exist build\fwt mkdir build\fwt
cl /nologo /EHsc /std:c++17 /W4 /D_CRT_SECURE_NO_WARNINGS /Febuild\fwarp_test.exe /Fobuild\fwt\ tests\fwarp_test.cpp || exit /b 1
build\fwarp_test.exe || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\fwarp.obj src\fwarp.cpp || exit /b 1
rem #166315 CLOCK log core (clockhealth_core.h, used by hitchlog.cpp): synthetic clock faults -> flags
cl /nologo /EHsc /std:c++17 /W4 /D_CRT_SECURE_NO_WARNINGS /Febuild\clockhealth_test.exe /Fobuild\ tests\clockhealth_test.cpp || exit /b 1
build\clockhealth_test.exe || exit /b 1
rem #185936 few-cores gate for AX/PD (+AW); LW2 ungated #189733
cl /nologo /EHsc /std:c++17 /W4 /D_CRT_SECURE_NO_WARNINGS /Febuild\fewcores_test.exe /Fobuild\ tests\fewcores_test.cpp || exit /b 1
build\fewcores_test.exe || exit /b 1
rem who crashed: our mod / another mod / driver / Windows / game, unload trace (crashblame.cpp; human #94391/#94396)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\crashblame.obj src\crashblame.cpp || exit /b 1
rem GPU removal reason for crash records (#96825) + its offline test with a fake removed device
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\devremoved.obj src\devremoved.cpp || exit /b 1
cl /nologo /EHsc /std:c++17 /W3 /DUNICODE /D_UNICODE /Febuild\devremoved_test.exe /Fobuild\ptsh\ tests\devremoved_test.cpp src\devremoved.cpp || exit /b 1
build\devremoved_test.exe || exit /b 1
rem #192866 freeze heartbeat (heartbeat.cpp; [Debug] Heartbeat = 1): ring/format test + [Debug] Dred 0 -> 1 migration (no game)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\heartbeat.obj src\heartbeat.cpp || exit /b 1
if not exist build\hbt mkdir build\hbt
cl /nologo /Od /EHsc /std:c++17 /W4 /UNDEBUG /Febuild\heartbeat_test.exe /Fobuild\hbt\ tests\heartbeat_test.cpp || exit /b 1
build\heartbeat_test.exe || exit /b 1
rem #913 own-process thread walk (ownthreads.h, used by perfsnap + heartbeat + FLP): same set as Toolhelp, exits seen
if not exist build\owt mkdir build\owt
cl /nologo /O2 /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /Febuild\ownthreads_test.exe /Fobuild\owt\ tests\ownthreads_test.cpp || exit /b 1
build\ownthreads_test.exe >nul || exit /b 1
rem #203880 known-build Resolve fast path: exact original bytes required (another mod's hook in a wildcard span is skipped)
if not exist build\kst mkdir build\kst
cl /nologo /Od /EHsc /std:c++17 /W4 /WX /UNDEBUG /Febuild\knownsite_test.exe /Fobuild\kst\ tests\knownsite_test.cpp || exit /b 1
build\knownsite_test.exe || exit /b 1
rem GH #152: GpuOpt patches only command-list vtables owned by the D3D12 runtime, never a proxy (ReShade dxgi.dll)
cl /nologo /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /Febuild\listowner_test.exe /Fobuild\ tests\listowner_test.cpp || exit /b 1
build\listowner_test.exe || exit /b 1
rem GH #133/#134 presenter role: a DLSS-G pacer thread (no game frame) must not draw on the game queue (no game/device)
if not exist build\prt mkdir build\prt
cl /nologo /EHsc /std:c++17 /W4 /Febuild\presenter_role_test.exe /Fobuild\prt\ tests\presenter_role_test.cpp || exit /b 1
build\presenter_role_test.exe || exit /b 1
rem #154769 FG rates: Ally/Proton FG proxy presents count as rendered frames; PC thread mode unchanged
if not exist build\fgr mkdir build\fgr
cl /nologo /EHsc /std:c++17 /W4 /Febuild\fgrates_test.exe /Fobuild\fgr\ tests\fgrates_test.cpp || exit /b 1
build\fgrates_test.exe || exit /b 1
rem version resource: CompanyName marks our mods for crashblame (#94704)
rc /nologo /fo build\nioh3_version.res ..\shared\nioh3_version.rc || exit /b 1
rem ShaderFiles (#165259): the embedded mod shader_dx12 files (shaderfile.rc) + the swap code
rc /nologo /fo build\shaderfile.res src\shaderfile.rc || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\shaderfile.obj src\shaderfile.cpp || exit /b 1
rem automatic crash upload (crashupload.cpp; [Report] CrashUpload = 1, CrashUrl; bridge #64881)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\crashupload.obj src\crashupload.cpp || exit /b 1
rem input ring (inputlog.cpp; controller edges, hotkeys, mod-menu selections; #64888)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\inputlog.obj src\inputlog.cpp || exit /b 1
rem Batch 3 pool optimizations (poolopt.cpp; [Patches] MeshletCap / PoolConsolidate / HybridPin / PrioFix)
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\poolopt.obj src\poolopt.cpp || exit /b 1
rem GPU optimizations (v1.9.18): DXB engine-native barrier pack + GpuUploadHeap L1 VRAM promotion
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\dxb_pack.obj src\dxb_pack.cpp || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE ^
   /Fobuild\gpu_uploadheap.obj src\gpu_uploadheap.cpp || exit /b 1
link /nologo /DLL /RELEASE /OUT:bin\Nioh3EngineFix.asi /PDB:build\Nioh3EngineFix.pdb /DEBUG:FULL /OPT:REF /OPT:ICF ^
   /DYNAMICBASE /NXCOMPAT /MACHINE:X64 ^
   /MERGE:schedbss=.data /MERGE:drgdata=.data /MERGE:dpdata=.data /MERGE:jtdata=.data /MERGE:pmdata=.data ^
   /MERGE:asdata=.data /MERGE:mpdata=.data /MERGE:expdata=.data /MERGE:latdata=.data /MERGE:wsdata=.data ^
   /MERGE:wldata=.data /MERGE:pfdata=.data /MERGE:sprdata=.data /MERGE:xdata=.data /MERGE:gldata=.data ^
   /MERGE:bpodata=.data /MERGE:fgdata=.data /MERGE:fwpdata=.data /MERGE:hvdata=.data /MERGE:scheddata=.data ^
   /MERGE:ssdata=.data /MERGE:kmdata=.data ^
   build\poolopt.obj build\dxb_pack.obj build\gpu_uploadheap.obj build\ossprobe.obj build\ossprobe_thunks.obj build\uimirror.obj build\fhlinger.obj build\updatecheck.obj build\gamerva.obj build\crashreport.obj build\crashblame.obj build\devremoved.obj build\heartbeat.obj build\nioh3_version.res build\shaderfile.res build\shaderfile.obj build\crashupload.obj build\perfsnap.obj build\fwarp.obj build\reportsend.obj build\inputlog.obj build\readprobe.obj build\readfix.obj build\ptstart.obj build\prefetch.obj build\loadonly.obj build\autocont.obj build\bootnotice.obj build\padguard.obj build\sonypad.obj build\padmaplock.obj build\aichainguard.obj build\aitimer120.obj build\groupthink120.obj build\charhelp.obj build\fullrate120.obj build\motionguard.obj build\resinfoguard.obj build\bannerguard.obj build\devresetguard.obj build\devresetguard_caves.obj build\assertguard.obj build\holdkeygap.obj build\fnprobe.obj build\padlat.obj build\tour.obj build\vpad.obj build\tilestats.obj build\loadstats.obj build\zinflate.obj build\libdeflate\deflate_decompress.obj build\libdeflate\zlib_decompress.obj build\libdeflate\adler32.obj build\libdeflate\utils.obj build\libdeflate\cpu_features.obj build\loadmem.obj build\dllmain.obj build\dxgidiag.obj build\osd.obj build\hitchlog.obj build\menu.obj build\savefiles.obj build\savelib.obj build\gpuopt.obj build\gimerge.obj build\skipfx.obj build\skipfx_ini.obj build\livectl.obj build\gpuprof.obj build\fgstamp.obj build\sp.obj build\psoswap.obj build\psojournal.obj build\memstats.obj build\upmirror.obj build\rebar.obj build\scenemirror.obj build\drawprep.obj build\meshflags.obj build\drawprep_caves.obj build\jt.obj build\jt_caves.obj build\pmode.obj build\pmode_caves.obj build\asyncslots.obj build\asyncslots_caves.obj build\timerres.obj build\thrsched.obj build\psomemo.obj build\bkstats.obj build\vfxstats.obj build\rnt.obj build\frameoverlap.obj build\replayprof.obj build\replayprof_thunks.obj build\cbvupload.obj build\cbvstage.obj build\samelook.obj build\samelook_caves.obj build\extraperf.obj build\extraperf_caves.obj build\mlprobe.obj build\dsubcount.obj build\mpccheck.obj build\mpcskip_caves.obj build\caves.obj build\streamspin_caves.obj build\kids_micro.obj build\wkgate.obj build\gpuopt_thunks.obj kernel32.lib user32.lib shell32.lib winhttp.lib advapi32.lib bcrypt.lib version.lib || exit /b 1
copy /y Nioh3EngineFix.ini bin\ >nul
rem Ship the Python helpers (only used with [SaveFiles] Native = 0; the default native path needs no Python).
py ..\..\tools\saves\build_package.py || exit /b 1
py ..\..\tools\saves\build_live_package.py || exit /b 1
if not exist bin\save_helpers mkdir bin\save_helpers
copy /y ..\..\tools\saves\dist\SaveSlots-after-exit.pyz bin\save_helpers\ >nul || exit /b 1
copy /y ..\..\tools\saves\dist\SaveSlots-live-title.pyz bin\save_helpers\ >nul || exit /b 1
echo built %~dp0bin\Nioh3EngineFix.asi
endlocal
