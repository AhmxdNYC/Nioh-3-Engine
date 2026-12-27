@echo off
rem Windows equivalent of build.sh: same Zig/Clang target and SEH flags.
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
rem Boss Rush Ki bar colours / gold Ki bar tint: its 5 game addresses unique on 3.00.02 + 3.00.01, displacement-only wildcards,
rem hook byte checks agree (skips the dump part when the dumps are absent); then the pure event -> colour mapping
rem human 2026-12-25 Stone of Penance anchor unique on each dumped game image + its block shift (0 on 3.0.2, 0x10 on 0x6B2D0427)
py -I tests\stone_shift_patterns_test.py
if errorlevel 1 (echo ERROR: stone_shift_patterns_test failed & exit /b 1)
if not exist build mkdir build
py -m ziglang cc -target x86_64-windows-gnu tests/stone_penance_test.c -o build/stone_penance_test.exe
if errorlevel 1 (echo ERROR: stone_penance_test did not build & exit /b 1)
build\stone_penance_test.exe
if errorlevel 1 (echo ERROR: stone_penance_test failed & exit /b 1)
py -I tests\rushki_patterns_test.py
if errorlevel 1 (echo ERROR: rushki_patterns_test failed & exit /b 1)
if not exist build mkdir build
py -m ziglang cc -target x86_64-windows-gnu tests/rush_kicolor_test.c -o build/rush_kicolor_test.exe
if errorlevel 1 (echo ERROR: rush_kicolor_test did not build & exit /b 1)
build\rush_kicolor_test.exe
if errorlevel 1 (echo ERROR: rush_kicolor_test failed & exit /b 1)
rem the entry loading screen names the mode being loaded (Boss Rush / Boss Match / Training): mode -> lines, unknown names, long names
py -m ziglang cc -target x86_64-windows-gnu tests/trip_label_test.c -o build/trip_label_test.exe
if errorlevel 1 (echo ERROR: trip_label_test did not build & exit /b 1)
build\trip_label_test.exe
if errorlevel 1 (echo ERROR: trip_label_test failed & exit /b 1)
rem Boss Rush real boss level: its 8 game functions unique on 3.00.02 + 3.00.01 (displacement-only wildcards) and the game's own
rem re-level sequence calls exactly them; then the pure plan / check (rush_reallevel_calc.h)
py -I tests\rush_reallevel_patterns_test.py
if errorlevel 1 (echo ERROR: rush_reallevel_patterns_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu tests/rush_reallevel_test.c -o build/rush_reallevel_test.exe
if errorlevel 1 (echo ERROR: rush_reallevel_test did not build & exit /b 1)
build\rush_reallevel_test.exe
if errorlevel 1 (echo ERROR: rush_reallevel_test failed & exit /b 1)
rem user 2026-12-23 Pick a move to repeat - move states (pure logic, offline)
py -m ziglang cc -target x86_64-windows-gnu tests/move_states_test.c -o build/move_states_test.exe
if errorlevel 1 (echo ERROR: move_states_test did not build & exit /b 1)
build\move_states_test.exe
if errorlevel 1 (echo ERROR: move_states_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu tests/move_list_panel_test.c -o build/move_list_panel_test.exe
if errorlevel 1 (echo ERROR: move_list_panel_test did not build & exit /b 1)
build\move_list_panel_test.exe
if errorlevel 1 (echo ERROR: move_list_panel_test failed & exit /b 1)
rem user 2026-12-23 a fresh round leaves the style meter exactly like a fresh fight (whole-struct compare + every SmFeed static)
py -m ziglang cc -target x86_64-windows-gnu -O0 -UNDEBUG tests/style_fresh_test.c -o build/style_fresh_test.exe
if errorlevel 1 (echo ERROR: style_fresh_test did not build & exit /b 1)
build\style_fresh_test.exe
if errorlevel 1 (echo ERROR: style_fresh_test failed & exit /b 1)
py -I tests\style_fresh_wiring_test.py
if errorlevel 1 (echo ERROR: style_fresh_wiring_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -O0 -UNDEBUG tests/boss_phase_rules_test.c -o build/boss_phase_rules_test.exe
if errorlevel 1 (echo ERROR: boss_phase_rules_test did not build & exit /b 1)
build\boss_phase_rules_test.exe
if errorlevel 1 (echo ERROR: boss_phase_rules_test failed & exit /b 1)
rem user 2026-12-25 v2: combo mode of Repeat move (his own AI picks only) against his own logged combos
py -m ziglang cc -target x86_64-windows-gnu -O0 -fms-extensions -Xclang -fasync-exceptions -UNDEBUG tests/combo_mode_test.c -o build/combo_mode_test.exe
if errorlevel 1 (echo ERROR: combo_mode_test did not build & exit /b 1)
build\combo_mode_test.exe
if errorlevel 1 (echo ERROR: combo_mode_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -O0 -UNDEBUG tests/plan_hold_test.c -o build/plan_hold_test.exe
if errorlevel 1 (echo ERROR: plan_hold_test did not build & exit /b 1)
build\plan_hold_test.exe
if errorlevel 1 (echo ERROR: plan_hold_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -O0 -UNDEBUG tests/death_mode_test.c -o build/death_mode_test.exe
if errorlevel 1 (echo ERROR: death_mode_test did not build & exit /b 1)
build\death_mode_test.exe
if errorlevel 1 (echo ERROR: death_mode_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -O0 -UNDEBUG tests/dmg_boost_test.c -o build/dmg_boost_test.exe
if errorlevel 1 (echo ERROR: dmg_boost_test did not build & exit /b 1)
build\dmg_boost_test.exe
if errorlevel 1 (echo ERROR: dmg_boost_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -O0 -UNDEBUG tests/chain_hist_test.c -o build/chain_hist_test.exe
if errorlevel 1 (echo ERROR: chain_hist_test did not build & exit /b 1)
build\chain_hist_test.exe
if errorlevel 1 (echo ERROR: chain_hist_test failed & exit /b 1)
py tests\chain_repeat_wiring_test.py
if errorlevel 1 (echo ERROR: chain_repeat_wiring_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -O0 -UNDEBUG tests/orphan_rules_test.c -o build/orphan_rules_test.exe
if errorlevel 1 (echo ERROR: orphan_rules_test did not build & exit /b 1)
build\orphan_rules_test.exe
if errorlevel 1 (echo ERROR: orphan_rules_test failed & exit /b 1)
py -I tests\orphan_wiring_test.py
if errorlevel 1 (echo ERROR: orphan_wiring_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall src/training.c -o Nioh3Training.asi -lgdi32 -lmsimg32
if errorlevel 1 exit /b 1
rem #anybuild: every rvas.json pattern unique on game 3.00.02 + 3.00.01 with displacement-only wildcards, no call through B + Grva
rem (skips the dump part when the dumps are absent)
py -I tests\test_anybuild_patterns.py
if errorlevel 1 (echo ERROR: test_anybuild_patterns failed & exit /b 1)
rem #anybuild: GrFn never calls B + 0 (a game function not found on this build is skipped, returns 0)
py -m ziglang cc -O2 -fms-extensions -Xclang -fasync-exceptions tests/grfn_test.c -o "%TEMP%\n3tr_grfn_test.exe" 2>nul
if errorlevel 1 (echo ERROR: grfn_test did not build & exit /b 1)
"%TEMP%\n3tr_grfn_test.exe"
if errorlevel 1 (echo ERROR: grfn_test failed & exit /b 1)
copy /y "..\..\data\boss-action-record.tsv" "Nioh3Training_action_records.tsv" >nul
if errorlevel 1 exit /b 1
echo built %~dp0Nioh3Training.asi
exit /b 0
