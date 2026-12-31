@echo off
rem Boss Rush (Nioh3BossRush.dll, tools plan section 5 / batch E): its own mod, own [Mods] BossRush switch, own tab (page.BossRush.Home).
rem Two halves, one DLL: a run of bosses (bossrush.cpp, common\boss_run) and one boss in his own arena (folder one, Boss Match until 2.0.28).
rem Steps: the pure Boss Rush rules (tests below), then the DLL. Needs MSVC (cl, link) + Windows SDK: PATH, ..\..\tools\msvc, vswhere.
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
if not exist bin mkdir bin
if not exist build mkdir build
rem warn-only: hard-coded game addresses (base + fixed RVA) that are not found by byte pattern (tools\check_fixed_rvas.py)
py -I "%~dp0..\..\tools\check_fixed_rvas.py" > build\fixed_rvas.txt 2>&1 || echo WARNING: fixed game RVAs not found by pattern - see build\fixed_rvas.txt and notes\aob-audit.md
rem what this mod's own manifest.ini has to say (that it parses is the core's test)
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
rem Boss Rush v1: custom list, run state, win / death observers (pure logic, offline). What needs another module too (the presets on the
rem shipped catalogue, the phases on the Combat tool's timer, the end card's style rank) is mod\tests\contracts: always run by fastrel.
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\boss_rush_test.obj /Febuild\boss_rush_test.exe tests\boss_rush_test.cpp >build\boss_rush_test.txt 2>&1 || (type build\boss_rush_test.txt & exit /b 1)
build\boss_rush_test.exe >build\boss_rush_test.out || (type build\boss_rush_test.out & exit /b 1)
findstr /c:"checks" build\boss_rush_test.out
rem Boss Rush records: keys, assists, compare / merge, parse / serialize, bad and old files, the shared atomic save (pure logic + temp files)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\rush_records_test.obj /Febuild\rush_records_test.exe tests\rush_records_test.cpp >build\rush_records_test.txt 2>&1 || (type build\rush_records_test.txt & exit /b 1)
build\rush_records_test.exe || exit /b 1
rem The end of a run: the card, "Fight again", leaving the arena (pure logic)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\rush_end_test.obj /Febuild\rush_end_test.exe tests\rush_end_test.cpp >build\rush_end_test.txt 2>&1 || (type build\rush_end_test.txt & exit /b 1)
build\rush_end_test.exe || exit /b 1
rem The old Boss Match mod's settings and data move in once, its files stay as a backup (temp folders)
cl /nologo /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /I.. /Fobuild\match_carry_test.obj /Febuild\match_carry_test.exe tests\match_carry_test.cpp /link kernel32.lib >build\match_carry_test.txt 2>&1 || (type build\match_carry_test.txt & exit /b 1)
build\match_carry_test.exe || exit /b 1
rem One boss: its difficulty, a fight followed to its win or loss, its records (pure logic)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\one_boss_test.obj /Febuild\one_boss_test.exe tests\one_boss_test.cpp >build\one_boss_test.txt 2>&1 || (type build\one_boss_test.txt & exit /b 1)
build\one_boss_test.exe || exit /b 1
rem Saved runs and their codes: there and back, broken and forged codes, the file (pure logic, a stand-in clipboard)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\saved_runs_test.obj /Febuild\saved_runs_test.exe tests\saved_runs_test.cpp >build\saved_runs_test.txt 2>&1 || (type build\saved_runs_test.txt & exit /b 1)
build\saved_runs_test.exe || exit /b 1
rem Random weather: the pick, and the weather given back however a run ends (pure logic, a stand-in for the Weather mod)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\rush_weather_test.obj /Febuild\rush_weather_test.exe tests\rush_weather_test.cpp >build\rush_weather_test.txt 2>&1 || (type build\rush_weather_test.txt & exit /b 1)
build\rush_weather_test.exe || exit /b 1
rem ---- One boss (folder one)
rem #anybuild: every address pattern of this mod unique on 3.00.01 + 3.00.02, wildcards only on displacements / branch targets
rem (capstone), native heads by name; skips without the dumps.
py -I "%~dp0tools\gen_rvas.py" --check || exit /b 1
py -I "%~dp0..\..\tools\anybuild_patterns.py" --name BossRematch --rvas mod/bossrush/rvas.json --sites mod/bossrush/one/common/sites_gen.h || exit /b 1
rem menu rules: removed on/off switches, live settings, no other mod's rows
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\menu_rules_test.obj /Febuild\menu_rules_test.exe tests\menu_rules_test.cpp >build\menu_rules_test.txt 2>&1 || (type build\menu_rules_test.txt & exit /b 1)
build\menu_rules_test.exe || exit /b 1
rem the Trips tool missing / older / there: arena list, fast load settings, trip start (bossrush/one/trips_client.h)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\trips_client_test.obj /Febuild\trips_client_test.exe tests\trips_client_test.cpp >build\trips_client_test.txt 2>&1 || (type build\trips_client_test.txt & exit /b 1)
build\trips_client_test.exe || exit /b 1
rem the end gate's page: which end-mission boxes it replaces, the game's own box in every other case (bossrush/one/rm_endbox.cpp)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\endbox_test.obj /Febuild\endbox_test.exe tests\endbox_test.cpp >build\endbox_test.txt 2>&1 || (type build\endbox_test.txt & exit /b 1)
build\endbox_test.exe || exit /b 1
rem a boss without a mission: his trip, his fight, its end (bossrush/one/reach_calc.h)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\reach_test.obj /Febuild\reach_test.exe tests\reach_test.cpp >build\reach_test.txt 2>&1 || (type build\reach_test.txt & exit /b 1)
build\reach_test.exe || exit /b 1
rem a match after a death: everything back once, before the fight (bossrush/one/retry_refill_calc.h)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\retry_refill_test.obj /Febuild\retry_refill_test.exe tests\retry_refill_test.cpp >build\retry_refill_test.txt 2>&1 || (type build\retry_refill_test.txt & exit /b 1)
build\retry_refill_test.exe || exit /b 1
rem a death in a fight costs no Amrita: whose death it is, and the place in the game's code (bossrush/one/amrita_keep_calc.h), on every dump there is
findstr /v /b "#include" one\rm_amrita.cpp >build\rm_amrita_src.inc
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\amrita_keep_test.obj /Febuild\amrita_keep_test.exe tests\amrita_keep_test.cpp >build\amrita_keep_test.txt 2>&1 || (type build\amrita_keep_test.txt & exit /b 1)
build\amrita_keep_test.exe || exit /b 1
py -I "%~dp0tests\amrita_keep_dumps.py" build\amrita_keep_test.exe || exit /b 1
rem the "match" service's state: every reader sees a match end (bossrush/one/match_state_calc.h)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\match_state_test.obj /Febuild\match_state_test.exe tests\match_state_test.cpp >build\match_state_test.txt 2>&1 || (type build\match_state_test.txt & exit /b 1)
build\match_state_test.exe || exit /b 1
rem Fight again directly: the mission flag offsets read from the game's own reset, both forms (bossrush/one/fresh_mission_calc.h)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\fresh_mission_test.obj /Febuild\fresh_mission_test.exe tests\fresh_mission_test.cpp >build\fresh_mission_test.txt 2>&1 || (type build\fresh_mission_test.txt & exit /b 1)
build\fresh_mission_test.exe || exit /b 1
rem the journey a fight counts for (bossrush/one/journey_calc.h)
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\gate_start_test.obj /Febuild\gate_start_test.exe tests\gate_start_test.cpp >build\gate_start_test.txt 2>&1 || (type build\gate_start_test.txt & exit /b 1)
build\gate_start_test.exe Nioh3BossRematch_bosses.tsv || exit /b 1
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\journey_test.obj /Febuild\journey_test.exe tests\journey_test.cpp >build\journey_test.txt 2>&1 || (type build\journey_test.txt & exit /b 1)
build\journey_test.exe || exit /b 1
rem the page bridge: attach / queue / worker / close / stale / cover / hosted test (menu\menu_bridge_impl.h)
cl /nologo /EHsc /std:c++17 /W4 /WX /DUNICODE /D_UNICODE /Fobuild\menu_bridge_harness.obj /Febuild\menu_bridge_harness.exe tests\menu_bridge_harness.cpp /link kernel32.lib user32.lib gdi32.lib >build\menu_bridge_harness.txt 2>&1 || (type build\menu_bridge_harness.txt & exit /b 1)
build\menu_bridge_harness.exe || exit /b 1
rem The DLL (zig c++, as soulcores / jumpscare). Static C++ runtime pieces only: the game folder ships no libstdc++ / libgcc.
rem -fno-exceptions: no C++ try / catch here; clang windows-gnu C++ cleanups crash the compiler with -fasync-exceptions (kept for the SEH reads).
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -fno-exceptions -Xclang -fasync-exceptions -std=c++17 -Wall -Wno-unused-function -fvisibility=hidden bossrush.cpp ^
   one\main.cpp one\sites.cpp one\hooks.cpp one\bosslog.cpp one\rematch.cpp one\rm_say.cpp one\rm_start.cpp one\rm_rows.cpp one\rm_attempt.cpp ^
   one\rm_calls.cpp one\rm_level.cpp one\rm_warp.cpp one\rm_waves.cpp one\rm_fight.cpp one\rm_scroll.cpp one\rm_cover.cpp one\rm_again.cpp one\rm_arena.cpp ^
   one\rm_menu.cpp one\rm_menu_rows.cpp one\rm_commands.cpp one\rm_endbox.cpp one\rm_reach.cpp one\rm_amrita.cpp one\ui.cpp one\remote.cpp one\gamerva.cpp one\keepgear.cpp one\vmargs.cpp ^
   -o build\Nioh3BossRush.dll -lgdi32 -luser32 >build\dll.txt 2>&1 || (type build\dll.txt & exit /b 1)
echo built %~dp0build\Nioh3BossRush.dll
endlocal
