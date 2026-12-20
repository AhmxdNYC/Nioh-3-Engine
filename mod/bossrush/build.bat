@echo off
rem Boss Rush (Nioh3BossRush.dll, tools plan section 5 / batch E): its own mod, own [Mods] BossRush switch, own tab (page.BossRush).
rem Steps: the pure Boss Rush rules (tests below), then the DLL. Needs MSVC (cl, link) + Windows SDK: PATH, ..\..\tools\msvc, vswhere.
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
if exist "%~dp0..\..\tools\msvc\setup_x64.bat" ( call "%~dp0..\..\tools\msvc\setup_x64.bat" & goto :have )
if exist "tools\msvc\setup_x64.bat" ( call "tools\msvc\setup_x64.bat" & goto :have )
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
        call "%%i\VC\Auxiliary\Build\vcvars64.bat" >nul
    )
)
:have
where cl >nul 2>nul || (echo ERROR: no MSVC toolchain found & exit /b 1)
if not exist build mkdir build
if not exist bin mkdir bin
rem Boss Rush v1: presets from the shipped catalogue, custom list, run state, win / death observers (pure logic, offline)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\boss_rush_test.obj /Febuild\boss_rush_test.exe tests\boss_rush_test.cpp >build\boss_rush_test.txt 2>&1 || (type build\boss_rush_test.txt & exit /b 1)
build\boss_rush_test.exe ..\Nioh3BossRematch\Nioh3BossRematch_bosses.tsv >build\boss_rush_test.out || (type build\boss_rush_test.out & exit /b 1)
findstr /c:"checks" build\boss_rush_test.out
rem Boss Rush records: keys, assists, compare / merge, parse / serialize, bad and old files, the shared atomic save (pure logic + temp files)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\rush_records_test.obj /Febuild\rush_records_test.exe tests\rush_records_test.cpp >build\rush_records_test.txt 2>&1 || (type build\rush_records_test.txt & exit /b 1)
build\rush_records_test.exe || exit /b 1
rem 2.0.28 Boss Rush end card: the run's style rank from Nioh3StyleMeter_FightLog (baseline, off / not rating, the last result's wait)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\rush_style_test.obj /Febuild\rush_style_test.exe tests\rush_style_test.cpp >build\rush_style_test.txt 2>&1 || (type build\rush_style_test.txt & exit /b 1)
build\rush_style_test.exe || exit /b 1
rem The DLL (zig c++, as soulcores / jumpscare). Static C++ runtime pieces only: the game folder ships no libstdc++ / libgcc.
rem -fno-exceptions: no C++ try / catch here; clang windows-gnu C++ cleanups crash the compiler with -fasync-exceptions (kept for the SEH reads).
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -fno-exceptions -Xclang -fasync-exceptions -std=c++17 -Wall -Wno-unused-function -fvisibility=hidden bossrush.cpp -o build\Nioh3BossRush.dll >build\dll.txt 2>&1 || (type build\dll.txt & exit /b 1)
echo built %~dp0build\Nioh3BossRush.dll
endlocal
