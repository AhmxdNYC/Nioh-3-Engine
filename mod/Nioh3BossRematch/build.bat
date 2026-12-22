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
if not "%ERRORLEVEL%"=="0" (echo ERROR: an fps measurement still holds the measuring lock, or the lock check itself failed - build not started & exit /b %ERRORLEVEL%)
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
%PYX% "%~dp0..\..\tools\check_fixed_rvas.py" > build\fixed_rvas.txt 2>&1 || echo WARNING: fixed game RVAs not found by pattern - see build\fixed_rvas.txt and notes\aob-audit.md
rem S25: the soul-core forms, their sites, overlay and keys live in Nioh3SoulCores.dll (mod\soulcores); none are compiled here.
rem #187093 incremental: cl / link run through ..\shared\clinc.py (rerun only when out of date; NIOH3_FULL_BUILD=1 = all).
rem #187125 feature gate: boss_rematch TUs may include only boss_rematch, mod\common, mod\shared + ..\shared\feature_deps.json.
set "INC="
for /f "usebackq delims=" %%p in (`py -I -S -c "import sys; print(sys.executable)" 2^>nul`) do set "INC="%%p" -I -S ..\shared\clinc.py"
set "NIOH3_DEPCHECK=%~dp0..\shared\feature_deps.json"
set CF=/nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE
for %%f in (main sites hooks bosslog rematch training ui remote gamerva keepgear loot_clear vmargs) do (
    %INC% cl %CF% /Fobuild\%%f.obj ..\boss_rematch\%%f.cpp || exit /b 1
)
%INC% link /nologo /DLL /RELEASE /OUT:bin\Nioh3BossRematch.asi /PDB:build\Nioh3BossRematch.pdb /DEBUG:FULL /OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT /MACHINE:X64 ^
   build\main.obj build\sites.obj build\hooks.obj build\bosslog.obj build\rematch.obj build\training.obj build\ui.obj build\remote.obj build\gamerva.obj build\keepgear.obj build\loot_clear.obj build\vmargs.obj kernel32.lib user32.lib gdi32.lib || exit /b 1
rem #anybuild: every rvas.json / sites_gen.h pattern unique on 3.00.01 + 3.00.02, wildcards only on displacements / branch targets
rem (capstone), native heads by name; skips without the dumps.
%PYX% "%~dp0tools\gen_rvas.py" --check || exit /b 1
%PYX% "%~dp0..\..\tools\anybuild_patterns.py" --name BossRematch --rvas mod/Nioh3BossRematch/rvas.json --sites mod/boss_rematch/common/sites_gen.h || exit /b 1
rem B8 (2.0.26 audit): Boss Rematch menu rules - removed on/off switches, live settings, no other mod's rows, Training-off texts
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\menu_rules_test.obj /Febuild\menu_rules_test.exe tests\menu_rules_test.cpp >build\menu_rules_test.txt 2>&1 || (type build\menu_rules_test.txt & exit /b 1)
build\menu_rules_test.exe || exit /b 1
rem 2.0.28: the overlay log names ControllerFeatures=0 as why the pad is not hooked, not "no xinput import" (pure logic, offline)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\pad_hook_test.obj /Febuild\pad_hook_test.exe tests\pad_hook_test.cpp >build\pad_hook_test.txt 2>&1 || (type build\pad_hook_test.txt & exit /b 1)
build\pad_hook_test.exe || exit /b 1
rem [Menu] Hotkey: None = no key, the shared key names (shared/key_names.h), an unknown name is told apart
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\hotkey_test.obj /Febuild\hotkey_test.exe tests\hotkey_test.cpp >build\hotkey_test.txt 2>&1 || (type build\hotkey_test.txt & exit /b 1)
build\hotkey_test.exe || exit /b 1
rem G-br: Training only through Core ctx keys (tr_ctx_calc.h, shared/match_fight_ctx_calc.h) + no non-trip Nioh3Training_* name left
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\tr_ctx_test.obj /Febuild\tr_ctx_test.exe tests\tr_ctx_test.cpp >build\tr_ctx_test.txt 2>&1 || (type build\tr_ctx_test.txt & exit /b 1)
build\tr_ctx_test.exe || exit /b 1
rem the Trips tool missing / older / there: arena list, fast load settings, trip start (boss_rematch/trips_client.h)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\trips_client_test.obj /Febuild\trips_client_test.exe tests\trips_client_test.cpp >build\trips_client_test.txt 2>&1 || (type build\trips_client_test.txt & exit /b 1)
build\trips_client_test.exe || exit /b 1
rem what Boss Rematch asks of Training, with Training there / off / older / no Core, and no other link to it (boss_rematch/training_svc.h)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\training_svc_test.obj /Febuild\training_svc_test.exe tests\training_svc_test.cpp >build\training_svc_test.txt 2>&1 || (type build\training_svc_test.txt & exit /b 1)
build\training_svc_test.exe || exit /b 1
rem the "match" service's state: the Style Meter and Training's menu both see a match end (boss_rematch/match_state_calc.h)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\match_state_test.obj /Febuild\match_state_test.exe tests\match_state_test.cpp >build\match_state_test.txt 2>&1 || (type build\match_state_test.txt & exit /b 1)
build\match_state_test.exe || exit /b 1
rem Fight again directly: the mission flag offsets read from the game's own reset, both forms (boss_rematch/fresh_mission_calc.h)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\fresh_mission_test.obj /Febuild\fresh_mission_test.exe tests\fresh_mission_test.cpp >build\fresh_mission_test.txt 2>&1 || (type build\fresh_mission_test.txt & exit /b 1)
build\fresh_mission_test.exe || exit /b 1
rem 2.0.28: hosted menu bridge provider (menu\menu_bridge_impl.h attach / queue / worker / close / stale / cover / hosted test; pure logic, offline)
cl /nologo /EHsc /std:c++17 /W4 /WX /DUNICODE /D_UNICODE /Fobuild\menu_bridge_harness.obj /Febuild\menu_bridge_harness.exe tests\menu_bridge_harness.cpp /link kernel32.lib user32.lib gdi32.lib >build\menu_bridge_harness.txt 2>&1 || (type build\menu_bridge_harness.txt & exit /b 1)
build\menu_bridge_harness.exe || exit /b 1
copy /y Nioh3BossRematch.ini bin\ >nul || exit /b 1
copy /y Nioh3BossRematch_bosses.tsv bin\ >nul || exit /b 1
echo built %~dp0bin\Nioh3BossRematch.asi
endlocal
