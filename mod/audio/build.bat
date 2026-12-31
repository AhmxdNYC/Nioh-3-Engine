@echo off
rem Nioh3Audio.dll - Live Boss Music Jukebox & loose audio bank mod manager (F10 Audio tab). Offline build.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
set QG_BUILD_NOWAIT=1
where cl >nul 2>nul && goto :have_cl
if exist "%~dp0..\..\tools\msvc\setup_x64.bat" (
    call "%~dp0..\..\tools\msvc\setup_x64.bat"
) else if exist "tools\msvc\setup_x64.bat" (
    call "tools\msvc\setup_x64.bat"
)
:have_cl
where cl >nul 2>nul || (echo cl not found: run the MSVC setup first & exit /b 1)
where py >nul 2>nul || (echo py not found & exit /b 1)
if not exist build\t mkdir build\t
py -I tools\gen_rvas.py --check || exit /b 1
py -I ..\..\tools\anybuild_patterns.py --name Audio --rvas mod/audio/rvas.json || exit /b 1
set "CF=/nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
cl %CF% /W4 /Fobuild\ audio.cpp audio_page.cpp audio_gamerva.cpp || exit /b 1
link /nologo /DLL /OUT:build\Nioh3Audio.dll /PDB:build\Nioh3Audio.pdb /DEBUG:FULL /OPT:REF /OPT:ICF ^
    build\audio.obj build\audio_page.obj build\audio_gamerva.obj ^
    kernel32.lib user32.lib || exit /b 1
echo built %~dp0build\Nioh3Audio.dll

rem ---- offline tests ----
set "TF=/nologo /EHsc /std:c++17 /W4 /WX /DUNICODE /D_UNICODE /Fobuild\t\"
cl %TF% /Febuild\audio_test.exe tests\audio_test.cpp audio_page.cpp || exit /b 1
build\audio_test.exe build\Nioh3Audio.dll || exit /b 1
exit /b 0
