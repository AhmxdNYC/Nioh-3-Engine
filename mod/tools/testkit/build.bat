@echo off
rem Nioh3TestKit.dll - developer tool: the automatic tour, the virtual pad, the pad recorder. Never shipped (ship.ini Ship=0). Offline build. No install.
call "%~dp0..\..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if exist "%~dp0..\..\..\tools\msvc\setup_x64.bat" call "%~dp0..\..\..\tools\msvc\setup_x64.bat"
where cl >nul 2>nul || (echo cl not found: run the MSVC setup first & exit /b 1)
if not exist build mkdir build
where py >nul 2>nul || (echo py not found: the checks need Python & exit /b 1)
py -I tools\gen_rvas.py --check || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /WX /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ testkit.cpp vpad.cpp tour.cpp tk_gamerva.cpp || exit /b 1
link /nologo /DLL /OUT:build\Nioh3TestKit.dll /OPT:REF /OPT:ICF build\testkit.obj build\vpad.obj build\tour.obj build\tk_gamerva.obj kernel32.lib user32.lib psapi.lib || exit /b 1
copy /y Nioh3TestKit.ini build\Nioh3TestKit.ini >nul || exit /b 1
echo built %~dp0build\Nioh3TestKit.dll

rem ---- offline tests (no game) ----
rem addresses on the game dumps (skipped without them), then the parts, then the DLL itself in a stand-in for the game
py -I tests\test_tk_sites.py || exit /b 1
py -I tests\run_tour_harness.py || exit /b 1
py -I tests\run_vpad_harness.py || exit /b 1
py -I tests\run_testkit_harness.py || exit /b 1
exit /b 0
