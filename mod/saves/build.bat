@echo off
rem Nioh3Saves.dll - save copies, backups and switching at the title screen, with its own Saves page. Offline build. No install.
rem No test reads the real save folder: every one points LOCALAPPDATA at a made-up temp folder and uses made-up saves.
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
where py >nul 2>nul || (echo py not found & exit /b 1)
if not exist build\t mkdir build\t
py -I tools\gen_rvas.py --check || exit /b 1
py -I ..\..\tools\anybuild_patterns.py --name Saves --rvas mod/saves/rvas.json || exit /b 1
set "CF=/nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
cl %CF% /W4 /Fobuild\ saves.cpp savespage.cpp saves_gamerva.cpp savefiles.cpp savelib.cpp savecrypt.cpp savetree.cpp || exit /b 1
link /nologo /DLL /OUT:build\Nioh3Saves.dll /PDB:build\Nioh3Saves.pdb /DEBUG:FULL /OPT:REF /OPT:ICF ^
    build\saves.obj build\savespage.obj build\saves_gamerva.obj build\savefiles.obj build\savelib.obj build\savecrypt.obj build\savetree.obj ^
    kernel32.lib user32.lib shell32.lib bcrypt.lib || exit /b 1
rem the Python helpers (only used with [SaveFiles] Native = 0; the default way needs no Python)
py -I ..\..\tools\saves\build_package.py || exit /b 1
py -I ..\..\tools\saves\build_live_package.py || exit /b 1
if not exist build\save_helpers mkdir build\save_helpers
for %%f in (after-exit live-title) do copy /y ..\..\tools\saves\dist\SaveSlots-%%f.pyz build\save_helpers\ >nul || exit /b 1
echo built %~dp0build\Nioh3Saves.dll

rem ---- offline tests (no game) ----
set "TF=/nologo /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /Fobuild\t\"
py -I tests\test_one_owner.py || exit /b 1
rem the page equals the record of Engine Fix's page
cl %TF% /WX /Febuild\page_test.exe tests\page_test.cpp || exit /b 1
build\page_test.exe tests\page_before.txt || exit /b 1
cl %TF% /WX /Febuild\saves_calc_test.exe tests\saves_calc_test.cpp || exit /b 1
build\saves_calc_test.exe || exit /b 1
rem the title gate and the save actions behind it
cl %TF% /O2 /MT /Febuild\savefiles_harness.exe tests\savefiles_harness.cpp /link shell32.lib || exit /b 1
build\savefiles_harness.exe || exit /b 1
rem the DLL alone, beside Present, and with a Core that has no services
cl %TF% /WX /Febuild\dll_test.exe tests\dll_test.cpp || exit /b 1
for %%m in (alone partners oldcore) do build\dll_test.exe build\Nioh3Saves.dll %%m || exit /b 1
exit /b 0
