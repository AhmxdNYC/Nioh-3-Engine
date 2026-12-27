@echo off
rem Build Nioh3BossRematch.asi (Release x64, /O2, static CRT). Needs MSVC (cl, link) + Windows SDK. Toolchain search: PATH, the
rem portable MSVC at ..\..\tools\msvc (or the main checkout's), then Visual Studio via vswhere.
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
rem warn-only: hard-coded game addresses (base + fixed RVA) that are not found by byte pattern (tools\check_fixed_rvas.py)
set "PYX=py -I"
where py >nul 2>nul || set "PYX=python -I"
%PYX% "%~dp0..\..\tools\check_fixed_rvas.py" > build\fixed_rvas.txt 2>&1
if errorlevel 1 echo WARNING: fixed game RVAs not found by pattern - see build\fixed_rvas.txt and notes\aob-audit.md
rem Public 1.8.0 ships soul-core forms (BR_SOULCORE=1). 1.7.90 compiled them out.
rem #187093 incremental: cl / link run through ..\shared\clinc.py (rerun only when out of date; NIOH3_FULL_BUILD=1 = all).
rem #187125 feature gate: boss_rematch TUs may include only boss_rematch, mod\common, mod\shared + ..\shared\feature_deps.json.
set "INC="
for /f "usebackq delims=" %%p in (`py -I -S -c "import sys; print(sys.executable)" 2^>nul`) do set "INC="%%p" -I -S ..\shared\clinc.py"
set "NIOH3_DEPCHECK=%~dp0..\shared\feature_deps.json"
set CF=/nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /DBR_SOULCORE=1
for %%f in (main sites hooks bosslog rematch training ui remote gamerva keepgear loot_clear vmargs) do (
    %INC% cl %CF% /Fobuild\%%f.obj ..\boss_rematch\%%f.cpp || exit /b 1
)
%INC% link /nologo /DLL /RELEASE /OUT:bin\Nioh3BossRematch.asi /PDB:build\Nioh3BossRematch.pdb /DEBUG:FULL /OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT /MACHINE:X64 ^
   build\main.obj build\sites.obj build\hooks.obj build\bosslog.obj build\rematch.obj build\training.obj build\ui.obj build\remote.obj build\gamerva.obj build\keepgear.obj build\loot_clear.obj build\vmargs.obj kernel32.lib user32.lib gdi32.lib || exit /b 1
rem GH #332: shortcut-tab chord during soul core forms (pure logic, offline)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\form_tab_chord_test.obj /Febuild\form_tab_chord_test.exe tests\form_tab_chord_test.cpp >build\form_tab_chord_test.txt 2>&1 || (type build\form_tab_chord_test.txt & exit /b 1)
build\form_tab_chord_test.exe || exit /b 1
rem #anybuild: every rvas.json / sites_gen.h pattern unique on 3.00.01 + 3.00.02, wildcards only on displacements / branch targets
rem (capstone), native heads by name; skips without the dumps. fn:MissionFlagsFresh is v2.02-only code (Fight again direct falls back).
%PYX% "%~dp0tools\gen_rvas.py" --check || exit /b 1
%PYX% "%~dp0..\..\tools\anybuild_patterns.py" --name BossRematch --rvas mod/Nioh3BossRematch/rvas.json --sites mod/boss_rematch/common/sites_gen.h --absent "site fn:MissionFlagsFresh" || exit /b 1
rem Boss Rush v1: presets from the shipped catalogue, custom list, run state, win / death observers (pure logic, offline)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\boss_rush_test.obj /Febuild\boss_rush_test.exe tests\boss_rush_test.cpp >build\boss_rush_test.txt 2>&1 || (type build\boss_rush_test.txt & exit /b 1)
build\boss_rush_test.exe Nioh3BossRematch_bosses.tsv || exit /b 1
rem Boss Rush records: keys, assists, compare / merge, parse / serialize, bad and old files, the shared atomic save (pure logic + temp files)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\rush_records_test.obj /Febuild\rush_records_test.exe tests\rush_records_test.cpp >build\rush_records_test.txt 2>&1 || (type build\rush_records_test.txt & exit /b 1)
build\rush_records_test.exe || exit /b 1
rem human 2026-12-20: Depths: all floor bosses - pool filter / pick / fill (pure logic, offline)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\depths_pool_test.obj /Febuild\depths_pool_test.exe tests\depths_pool_test.cpp >build\depths_pool_test.txt 2>&1 || (type build\depths_pool_test.txt & exit /b 1)
build\depths_pool_test.exe || exit /b 1
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\depths_soak_test.obj /Febuild\depths_soak_test.exe tests\depths_soak_test.cpp >build\depths_soak_test.txt 2>&1 || (type build\depths_soak_test.txt & exit /b 1)
build\depths_soak_test.exe || exit /b 1
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\all_bosses_reach_test.obj /Febuild\all_bosses_reach_test.exe tests\all_bosses_reach_test.cpp >build\all_bosses_reach_test.txt 2>&1 || (type build\all_bosses_reach_test.txt & exit /b 1)
build\all_bosses_reach_test.exe Nioh3BossRematch_bosses.tsv || exit /b 1
rem user 2026-12-24: Boss start before the gate - gate points of the catalogue (pure logic, offline)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\gate_start_test.obj /Febuild\gate_start_test.exe tests\gate_start_test.cpp >build\gate_start_test.txt 2>&1 || (type build\gate_start_test.txt & exit /b 1)
build\gate_start_test.exe Nioh3BossRematch_bosses.tsv || exit /b 1
copy /y Nioh3BossRematch.ini bin\ >nul
copy /y Nioh3BossRematch_bosses.tsv bin\ >nul
echo built %~dp0bin\Nioh3BossRematch.asi
endlocal
