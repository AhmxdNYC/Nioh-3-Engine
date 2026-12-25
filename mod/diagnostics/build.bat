@echo off
rem Nioh3Diagnostics.dll (TASK #196197; 2.0.28 standalone). Offline build. No install.
rem Freeze log, report snapshot, profilers, FileLinger, live control. Compiles only mod/diagnostics + infra (shared/, common/,
rem tools' ABI headers, n3engine core_api.h).
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
set QG_BUILD_NOWAIT=1
if exist "%~dp0..\..\tools\msvc\setup_x64.bat" (
    call "%~dp0..\..\tools\msvc\setup_x64.bat"
) else if exist "tools\msvc\setup_x64.bat" (
    call "tools\msvc\setup_x64.bat"
)
where cl >nul 2>nul || (echo cl not found: run the MSVC setup first & exit /b 1)
if not exist build mkdir build
if not exist build\t mkdir build\t
where py >nul 2>nul && py -I tools\gen_rvas.py --check || exit /b 1
set "TF=/nologo /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS"
rem CLOCK log: made-up clock faults -> flags
cl %TF% /Febuild\clockhealth_test.exe /Fobuild\t\ tests\clockhealth_test.cpp || exit /b 1
build\clockhealth_test.exe || exit /b 1
rem is the graphics card the limit (common/gpu_busy.h)
cl %TF% /WX /Febuild\gpu_busy_test.exe /Fobuild\t\ tests\gpu_busy_test.cpp || exit /b 1
build\gpu_busy_test.exe || exit /b 1
rem freeze cause of a pause reason (GH #297)
cl %TF% /Febuild\hitch_cause_test.exe /Fobuild\t\ tests\hitch_cause_test.cpp || exit /b 1
build\hitch_cause_test.exe || exit /b 1
rem who holds a freeze up: over 200 threads, the logic threads named, one line per freeze, off by default
cl %TF% /Febuild\hitchwho_test.exe /Fobuild\t\ tests\hitchwho_test.cpp hitchwho.cpp /link kernel32.lib user32.lib || exit /b 1
build\hitchwho_test.exe || exit /b 1
rem #299 FileLinger: every way out of the ring closes the handle; the RefRelease template on the dumps
cl %TF% /Febuild\fhlinger_test.exe /Fobuild\t\ tests\fhlinger_test.cpp || exit /b 1
build\fhlinger_test.exe || exit /b 1
rem #299 FileLinger off: no lookup, byte, slot or log line
cl %TF% /Febuild\fhlinger_off_test.exe /Fobuild\t\ tests\fhlinger_off_test.cpp /link kernel32.lib user32.lib || exit /b 1
build\fhlinger_off_test.exe || exit /b 1
rem start rule: a feed that comes late, not at all, or without its installs
cl %TF% /Febuild\dg_start_calc_test.exe /Fobuild\t\ tests\dg_start_calc_test.cpp || exit /b 1
build\dg_start_calc_test.exe || exit /b 1
rem one key of a settings section text
cl %TF% /Febuild\dg_settings_calc_test.exe /Fobuild\t\ tests\dg_settings_calc_test.cpp || exit /b 1
build\dg_settings_calc_test.exe || exit /b 1
rem switched off in the game: no frame time to others, and the pause is no freeze
cl %TF% /Febuild\dg_sink_test.exe /Fobuild\t\ tests\dg_sink_test.cpp dg_sink.cpp dg_feed.cpp perfsnap.cpp /link kernel32.lib user32.lib || exit /b 1
build\dg_sink_test.exe || exit /b 1
rem lines from before it is clear where they go: written when the feed appears, in order, once
cl %TF% /Febuild\dg_log_test.exe /Fobuild\t\ tests\dg_log_test.cpp dg_log.cpp /link kernel32.lib || exit /b 1
build\dg_log_test.exe || exit /b 1
rem asset log and loading times: event ring, load book, report sections, Mod Forge state, the menu row's texts
cl /nologo /Od /EHsc /std:c++17 /W4 /UNDEBUG /Febuild\assetlog_test.exe /Fobuild\t\ tests\assetlog_test.cpp || exit /b 1
build\assetlog_test.exe || exit /b 1
rem its signatures on 3.00.02 and 3.00.01, decoded to the hand-found functions, caller counts (skips without the dumps)
where py >nul 2>nul && py -I tests\test_assetlog_patterns.py || exit /b 1
rem particle counters of a report window
cl %TF% /Febuild\vfxstats_test.exe /Fobuild\t\ tests\vfxstats_test.cpp || exit /b 1
build\vfxstats_test.exe || exit /b 1
rem report snapshot
cl %TF% /Febuild\perfsnap_test.exe /Fobuild\t\ tests\perfsnap_test.cpp perfsnap.cpp /link kernel32.lib user32.lib || exit /b 1
build\perfsnap_test.exe build\perfsnap_sample.json build\perfsnap_sample.txt >nul || exit /b 1
rem engine code the probes check or patch, on the game dumps (skips without them)
where py >nul 2>nul && py -I tests\test_dg_sites.py || exit /b 1
rem its keys are in its own ini only, with the values the code uses
where py >nul 2>nul && py -I tests\test_dg_ini.py || exit /b 1
set "CF=/nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
cl %CF% /Fobuild\ diagnostics.cpp dg_feed.cpp dg_log.cpp dg_sink.cpp dg_sites.cpp dg_gamerva.cpp ^
    hitchlog.cpp hitchwho.cpp perfsnap.cpp memstats.cpp dxgidiag.cpp gpuprof.cpp mlprobe.cpp mpccheck.cpp ^
    jt.cpp sp.cpp fhlinger.cpp fnprobe.cpp livectl.cpp replayprof.cpp assetlog.cpp ossprobe.cpp dsubcount.cpp vfxstats.cpp bkstats.cpp padlat.cpp || exit /b 1
ml64 /nologo /c /W3 /Fobuild\jt_caves.obj jt.asm || exit /b 1
ml64 /nologo /c /W3 /Fobuild\replayprof_thunks.obj replayprof.asm || exit /b 1
ml64 /nologo /c /W3 /Fobuild\ossprobe_thunks.obj ossprobe.asm || exit /b 1
link /nologo /DLL /OUT:build\Nioh3Diagnostics.dll /PDB:build\Nioh3Diagnostics.pdb /DEBUG:FULL /OPT:REF /OPT:ICF ^
    build\diagnostics.obj build\dg_feed.obj build\dg_log.obj build\dg_sink.obj build\dg_sites.obj build\dg_gamerva.obj ^
    build\hitchlog.obj build\hitchwho.obj build\perfsnap.obj build\memstats.obj build\dxgidiag.obj build\gpuprof.obj build\mlprobe.obj ^
    build\mpccheck.obj build\jt.obj build\jt_caves.obj build\sp.obj build\fhlinger.obj build\fnprobe.obj build\livectl.obj ^
    build\replayprof.obj build\replayprof_thunks.obj build\assetlog.obj build\ossprobe.obj build\ossprobe_thunks.obj build\dsubcount.obj build\vfxstats.obj build\bkstats.obj build\padlat.obj ^
    kernel32.lib user32.lib psapi.lib dxgi.lib d3d12.lib advapi32.lib version.lib || exit /b 1
copy /y Nioh3Diagnostics.ini build\ >nul || exit /b 1
echo built %~dp0build\Nioh3Diagnostics.dll
exit /b 0
