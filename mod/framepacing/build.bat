@echo off
rem Nioh3FramePacing.dll (TASK #196252; 2.0.28 standalone, audit crossmod #1/#3). Offline build. No install.
rem CPU pacing (TR, RTP, FLP / FPW / PollFix, TSTATE), frame overlap, the render-node timer, the 120 fps AI timers and the
rem present-mode log / VrrPresent with its own PM writer probes. Compiles only mod/framepacing + infra (shared/, common/, n3engine core_api.h).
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
set "CF=/nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
cl %CF% /Fobuild\ framepacing.cpp fp_gamerva.cpp pm_probes.cpp ^
    frameoverlap.cpp pmode.cpp timerres.cpp ^
    thrsched.cpp thrsched_rtp.cpp thrsched_flp.cpp thrsched_fpw.cpp ^
    rnt.cpp aitimer120.cpp fullrate120.cpp groupthink120.cpp || exit /b 1
link /nologo /DLL /OUT:build\Nioh3FramePacing.dll /PDB:build\Nioh3FramePacing.pdb /DEBUG:FULL /OPT:REF /OPT:ICF ^
    build\framepacing.obj build\fp_gamerva.obj build\pm_probes.obj build\frameoverlap.obj build\pmode.obj build\timerres.obj ^
    build\thrsched.obj build\thrsched_rtp.obj build\thrsched_flp.obj build\thrsched_fpw.obj build\rnt.obj ^
    build\aitimer120.obj build\fullrate120.obj build\groupthink120.obj ^
    kernel32.lib user32.lib d3d12.lib dxgi.lib advapi32.lib winmm.lib version.lib psapi.lib || exit /b 1
echo built %~dp0build\Nioh3FramePacing.dll

rem ---- offline tests (no game) ----
set "TF=/nologo /EHsc /std:c++17 /W4 /Fobuild\t\"
rem Nioh3FramePacing.ini: every key the sources read, same defaults, none left in the engine
where py >nul 2>nul && py -I tests\test_fp_ini.py || exit /b 1
rem the settings rows: TR / RTP switch rows, catalog rows over a real ini
cl %TF% /WX /DUNICODE /D_UNICODE /Febuild\fp_rows_test.exe tests\fp_rows_test.cpp || exit /b 1
build\fp_rows_test.exe "%~dp0." || exit /b 1
rem shared/codepatch.h FreezeGuard: two modules (own copies of the code) patch one page at the same time; a hang fails the test
cl %TF% /LD /WX /Febuild\t\freeze_mod.dll ..\shared\tests\freeze_mod.cpp || exit /b 1
copy /y build\t\freeze_mod.dll build\t\freeze_mod2.dll >nul || exit /b 1
cl %TF% /WX /Febuild\t\freeze_guard_test.exe ..\shared\tests\freeze_guard_test.cpp || exit /b 1
build\t\freeze_guard_test.exe || exit /b 1
rem AiTimer120 (half-rate AI step timers count real time at the 120 fps cap): thunks run in the game's value code
cl %TF% /Febuild\aitimer120_test.exe tests\aitimer120_test.cpp || exit /b 1
build\aitimer120_test.exe || exit /b 1
rem AiLog (GH #256): AI decision log line choice, budget and text
cl %TF% /Febuild\ailog_test.exe tests\ailog_test.cpp || exit /b 1
build\ailog_test.exe || exit /b 1
rem GroupTimer120: stock values at full speed, 60 counts/s at any fps, thunk run in the game's value code
cl %TF% /Febuild\groupthink120_test.exe tests\groupthink120_test.cpp || exit /b 1
build\groupthink120_test.exe || exit /b 1
cl %TF% /Febuild\aiclock120_test.exe tests\aiclock120_test.cpp || exit /b 1
build\aiclock120_test.exe || exit /b 1
cl %TF% /Febuild\aistepreal_sites_test.exe tests\aistepreal_sites_test.cpp || exit /b 1
build\aistepreal_sites_test.exe || exit /b 1
rem GH #290 AiStepTime: measured half-rate step length + the class site unique on the 3.00.01 / 3.00.02 dumps (skips without them)
cl %TF% /Febuild\aisteptime_test.exe tests\aisteptime_test.cpp || exit /b 1
build\aisteptime_test.exe || exit /b 1
cl %TF% /Febuild\fullrate120_test.exe tests\fullrate120_test.cpp || exit /b 1
build\fullrate120_test.exe || exit /b 1
exit /b 0
