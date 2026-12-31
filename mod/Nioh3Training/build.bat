@echo off
rem Windows equivalent of build.sh: same Zig/Clang target and SEH flags.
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
rem the Boss Rush / boss Ki bar / fight hook tests moved with their code to the Combat tool (tools/combat/build.bat)
if not exist build mkdir build
rem what this mod's own manifest.ini has to say (that it parses is the core's test)
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
rem (trip_label_test moved with trip_label_calc.h to the Trips tool: tools/trips/build.bat runs it)
rem 2.0.28 log tags: "[mod][level][area] " on every mod_base.h Log line (mod/common/n3logtag.h): format + rules, and the same
rem level/area as the report parser (launcher/shrine/linux/report_index.py; SKIP where that file is not on the branch)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -Wall ../common/tests/n3logtag_test.c -o build/n3logtag_test.exe || (echo ERROR: n3logtag_test did not build & exit /b 1)
build\n3logtag_test.exe || (echo ERROR: n3logtag_test failed & exit /b 1)
py -I ..\common\tests\n3logtag_xcheck.py build\n3logtag_test.exe || (echo ERROR: n3logtag_xcheck failed & exit /b 1)
rem the same through the real Log(): a dropped-in mod logs under ReportArea= of the manifest beside its DLL, core without one
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function -Wno-unknown-attributes ../common/tests/mod_base_area_test.c -o build/mod_base_area_test.exe || (echo ERROR: mod_base_area_test did not build & exit /b 1)
build\mod_base_area_test.exe ReportArea=meters meters || (echo ERROR: mod_base_area_test failed & exit /b 1)
build\mod_base_area_test.exe ReportArea=nosuch core || (echo ERROR: mod_base_area_test failed & exit /b 1)
build\mod_base_area_test.exe - core || (echo ERROR: mod_base_area_test failed & exit /b 1)
rem removing a boss waits for the frame's last character job (common/boss_spawn.h ActorDelete)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function ../common/tests/actor_delete_test.c -o build/actor_delete_test.exe || (echo ERROR: actor_delete_test did not build & exit /b 1)
build\actor_delete_test.exe || (echo ERROR: actor_delete_test failed & exit /b 1)
rem batch D: common/ef_svc.h (the overlay / menustate services)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -Wall ../common/tests/ef_svc_test.c -o build/ef_svc_test.exe || (echo ERROR: ef_svc_test did not build & exit /b 1)
build\ef_svc_test.exe || (echo ERROR: ef_svc_test failed & exit /b 1)
rem boss HP / Ki numbers text and geometry (mod/boss_numbers/boss_numbers.h, also Arts Proficiency's panel); nothing else ran it
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG -I../boss_numbers tests/boss_numbers_test.c -o build/boss_numbers_test.exe || (echo ERROR: boss_numbers_test did not build & exit /b 1)
build\boss_numbers_test.exe || (echo ERROR: boss_numbers_test failed & exit /b 1)
rem Training finds the Trips tool through Core's service only: missing / older tool = no table, no crash (training/trips_bind.h)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -Wall tests/trips_bind_test.c -o build/trips_bind_test.exe || (echo ERROR: trips_bind_test did not build & exit /b 1)
build\trips_bind_test.exe || (echo ERROR: trips_bind_test failed & exit /b 1)
rem INI_DEFAULTS_N = the rows of the defaults table (a short count never applies the tail rows)
py -I ..\shared\tests\ini_defaults_count_test.py || (echo ERROR: ini_defaults_count_test failed & exit /b 1)
rem Training's own menu tabs (training/menu): list order and filter stops, summon order, favorites + their one-time copy, title line
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -std=c++17 -Wall tests/tr_pages_calc_test.cpp -o build/tr_pages_calc_test.exe || (echo ERROR: tr_pages_calc_test did not build & exit /b 1)
build\tr_pages_calc_test.exe || (echo ERROR: tr_pages_calc_test failed & exit /b 1)
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -std=c++17 -Wall tests/tr_page_defaults_test.cpp -o build/tr_page_defaults_test.exe || (echo ERROR: tr_page_defaults_test did not build & exit /b 1)
build\tr_page_defaults_test.exe || (echo ERROR: tr_page_defaults_test failed & exit /b 1)
rem Fight options: the shared page (common/fight_options.h), and Training's side of it (training/boss_rules_host.h)
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -std=c++17 -Wall -Wno-unused-function ../common/tests/fight_options_test.cpp -o build/fight_options_test.exe || (echo ERROR: fight_options_test did not build & exit /b 1)
build\fight_options_test.exe || (echo ERROR: fight_options_test failed & exit /b 1)
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -std=c++17 -Wall -Wno-unused-function ../common/tests/fight_code_test.cpp -o build/fight_code_test.exe -luser32 || (echo ERROR: fight_code_test did not build & exit /b 1)
build\fight_code_test.exe || (echo ERROR: fight_code_test failed & exit /b 1)
rem a hit that would kill starts the game's own boss fight again (training/boss_reset.h)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -Wall -Wno-unused-function tests/boss_reset_test.c -o build/boss_reset_test.exe || (echo ERROR: boss_reset_test did not build & exit /b 1)
build\boss_reset_test.exe || (echo ERROR: boss_reset_test failed & exit /b 1)
rem your damage x100, a lost round boss, normal death: the rules, and that they are wired in (lost_boss_wiring_test.py runs with the Python tests)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -Wall -Wno-unused-function tests/dmg_boost_test.c -o build/dmg_boost_test.exe || (echo ERROR: dmg_boost_test did not build & exit /b 1)
build\dmg_boost_test.exe || (echo ERROR: dmg_boost_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -Wall -Wno-unused-function tests/orphan_rules_test.c -o build/orphan_rules_test.exe || (echo ERROR: orphan_rules_test did not build & exit /b 1)
build\orphan_rules_test.exe || (echo ERROR: orphan_rules_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -Wall -Wno-unused-function tests/death_mode_test.c -o build/death_mode_test.exe || (echo ERROR: death_mode_test did not build & exit /b 1)
build\death_mode_test.exe || (echo ERROR: death_mode_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -Wall -Wno-unused-function tests/boss_rules_host_test.c -o build/boss_rules_host_test.exe || (echo ERROR: boss_rules_host_test did not build & exit /b 1)
build\boss_rules_host_test.exe || (echo ERROR: boss_rules_host_test failed & exit /b 1)
rem Dojo practice (training/dojo): the pure rules, then the real DojoTick / hit user on fake actors and a fake Combat tool
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG -Wall tests/dojo_calc_test.c -o build/dojo_calc_test.exe || (echo ERROR: dojo_calc_test did not build & exit /b 1)
build\dojo_calc_test.exe || (echo ERROR: dojo_calc_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/dojo_game_test.c -o build/dojo_game_test.exe || (echo ERROR: dojo_game_test did not build & exit /b 1)
build\dojo_game_test.exe || (echo ERROR: dojo_game_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/arts_gauge_test.c -o build/arts_gauge_test.exe || (echo ERROR: arts_gauge_test did not build & exit /b 1)
build\arts_gauge_test.exe || (echo ERROR: arts_gauge_test failed & exit /b 1)
rem Add an enemy (training/enemies): the game's character table (both row sizes, damaged, missing) and the summon steps, then the page
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/enemy_list_test.c -o build/enemy_list_test.exe || (echo ERROR: enemy_list_test did not build & exit /b 1)
build\enemy_list_test.exe || (echo ERROR: enemy_list_test failed & exit /b 1)
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -std=c++17 -Wall -Wno-unused-function tests/enemy_page_test.cpp -o build/enemy_page_test.exe || (echo ERROR: enemy_page_test did not build & exit /b 1)
build\enemy_page_test.exe || (echo ERROR: enemy_page_test failed & exit /b 1)
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -std=c++17 -Wall -Wno-unused-function tests/practice_rows_test.cpp -o build/practice_rows_test.exe || (echo ERROR: practice_rows_test did not build & exit /b 1)
build\practice_rows_test.exe || (echo ERROR: practice_rows_test failed & exit /b 1)
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -std=c++17 -Wall -Wno-unused-function tests/practice_rhythm_test.cpp -o build/practice_rhythm_test.exe || (echo ERROR: practice_rhythm_test did not build & exit /b 1)
build\practice_rhythm_test.exe || (echo ERROR: practice_rhythm_test failed & exit /b 1)
rem the page rules every tab of ours has (common/page_kit_calc.h): cursor, window, when Back is pinned
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -Wall -Wno-unused-function ../common/tests/page_kit_test.c -o build/page_kit_calc_test.exe || (echo ERROR: common page_kit_test did not build & exit /b 1)
build\page_kit_calc_test.exe || (echo ERROR: common page_kit_test failed & exit /b 1)
rem every row of a long page can be reached, and Back is always on it (common/page_kit.h)
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -std=c++17 -Wall -Wno-unused-function ../common/tests/page_kit_long_test.cpp -o build/page_kit_long_test.exe || (echo ERROR: page_kit_long_test did not build & exit /b 1)
build\page_kit_long_test.exe || (echo ERROR: page_kit_long_test failed & exit /b 1)
rem the two boss lists without the Bosses tool: the real pages say what is missing and what to do
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -std=c++17 -Wall -Wno-unused-function tests/tr_no_bosses_test.cpp -o build/tr_no_bosses_test.exe -lgdi32 -lmsimg32 || (echo ERROR: tr_no_bosses_test did not build & exit /b 1)
build\tr_no_bosses_test.exe || (echo ERROR: tr_no_bosses_test failed & exit /b 1)
rem the moves of a boss by his state, the key that opens them, and his page
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG -Wall -Wno-unused-function tests/move_states_test.c -o build/move_states_test.exe || (echo ERROR: move_states_test did not build & exit /b 1)
build\move_states_test.exe Nioh3Training_boss_moves.tsv || (echo ERROR: move_states_test failed & exit /b 1)
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -std=c++17 -Wall -Wno-unused-function tests/tr_moves_test.cpp -o build/tr_moves_test.exe -lgdi32 -lmsimg32 || (echo ERROR: tr_moves_test did not build & exit /b 1)
build\tr_moves_test.exe || (echo ERROR: tr_moves_test failed & exit /b 1)
rem his combos (moves/boss_combos.h, move_combo.h), his last chains (move_chain_hist.h, boss key 2), the plans held for a combo, the delay from the move's end
for %%T in (combo_mode chain_hist plan_hold move_toggle) do (
    py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG -fms-extensions -Xclang -fasync-exceptions -w tests/%%T_test.c -o build/%%T_test.exe || (echo ERROR: %%T_test did not build & exit /b 1)
    build\%%T_test.exe || (echo ERROR: %%T_test failed & exit /b 1)
)
py -I tests\chain_repeat_wiring_test.py || (echo ERROR: chain_repeat_wiring_test failed & exit /b 1)
rem audit #12: the fight recorder takes Boss Rematch's ctx fight events (training/match_fight_ctx_game.h): loss, stale token,
rem Training owns the row, late clear, mission, ring catch-up (was Boss Rematch's test_fight_result / test_roster_ownership)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG -Wall tests/match_fight_ctx_test.c -o build/match_fight_ctx_test.exe || (echo ERROR: match_fight_ctx_test did not build & exit /b 1)
build\match_fight_ctx_test.exe || (echo ERROR: match_fight_ctx_test failed & exit /b 1)
rem Infinite health / Can't die: the rules, and the HP damage hook with them on a copy of the game's entry bytes
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG -Wall -Wno-unused-function tests/player_hp_test.c -o build/player_hp_test.exe || (echo ERROR: player_hp_test did not build & exit /b 1)
build\player_hp_test.exe || (echo ERROR: player_hp_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG -fms-extensions -Xclang -fasync-exceptions -fno-sanitize=all -Wall -Wno-unused-function tests/player_hp_entry_test.c -o build/player_hp_entry_test.exe || (echo ERROR: player_hp_entry_test did not build & exit /b 1)
build\player_hp_entry_test.exe || (echo ERROR: player_hp_entry_test failed & exit /b 1)
rem Training is C (src/training.c, one unity build) plus one C++ file for its own menu tabs (training/menu/training_pages.cpp, the
rem Page Provider runtime common/page_kit.h): the C object is linked into the C++ link. -fvisibility=hidden keeps the export list
rem to the dllexport functions (tests/exports_test.py checks it against tests/exports_expected.txt).
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -c -O2 -fms-extensions -Xclang -fasync-exceptions -Wall src/training.c -o build/training.o || exit /b 1
rem The C++ file has no __try: zig clang crashes (exit 5, no message) on C++ with -fasync-exceptions, so every SEH-guarded read /
rem game call it needs is a C function in training/menu/tr_pages_bridge.h, built with -fasync-exceptions in training.c.
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -std=c++17 -Wall -fvisibility=hidden ../training/menu/training_pages.cpp build/training.o -o Nioh3Training.asi -lgdi32 -lmsimg32 || exit /b 1
py -I tests\exports_test.py Nioh3Training.asi || (echo ERROR: exports_test failed - the export list changed & exit /b 1)
rem #anybuild: every rvas.json pattern unique on game 3.00.02 + 3.00.01 with displacement-only wildcards, no call through B + Grva
rem (skips the dump part when the dumps are absent)
py -I tests\test_anybuild_patterns.py || (echo ERROR: test_anybuild_patterns failed & exit /b 1)
rem the fields that the game moved between versions (Stone of Penance, which is in the save data): read by Training's own code from every dump
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O1 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/moved_fields_test.c -o build/moved_fields_test.exe || (echo ERROR: moved_fields_test did not build & exit /b 1)
set "DUMP_DIR=%NIOH3_DUMPS%"
if not defined DUMP_DIR set "DUMP_DIR=%~d0\nioh3-re"
build\moved_fields_test.exe "%DUMP_DIR%\exe-dlc3-30101\Nioh3.dump.exe" "%DUMP_DIR%\exe-dlc2-30002\Nioh3.dump.exe" "%DUMP_DIR%\exe-dlc2-day1\Nioh3.dump.exe" "%DUMP_DIR%\exe-baseline-pre-dlc2-e22c4a63\Nioh3.dump.exe" || (echo ERROR: moved_fields_test failed & exit /b 1)
rem Training's long moves bring the camera (common/put_camera.h): the mission entry, the field teleport
py -I tests\native_entry_test.py || (echo ERROR: native_entry_test failed & exit /b 1)
py -I tests\field_camera_test.py || (echo ERROR: field_camera_test failed & exit /b 1)
rem #anybuild: GrFn never calls B + 0 (a game function not found on this build is skipped, returns 0)
py -m ziglang cc -O2 -fms-extensions -Xclang -fasync-exceptions tests/grfn_test.c -o "%TEMP%\n3tr_grfn_test.exe" 2>nul || (echo ERROR: grfn_test did not build & exit /b 1)
"%TEMP%\n3tr_grfn_test.exe" || (echo ERROR: grfn_test failed & exit /b 1)
rem B4 save discipline: [Practice] saves write only the keys changed in game; a Mod Forge edit made meanwhile is kept
if not exist build mkdir build
rem infinite soul cores: a use is put back whoever started it (common/soul_use_game.h)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG -fno-sanitize=all -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/infinite_cores_test.c -o build/infinite_cores_test.exe || (echo ERROR: infinite_cores_test did not build & exit /b 1)
build\infinite_cores_test.exe || (echo ERROR: infinite_cores_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 tests/practice_ini_sync_test.c -o build/practice_ini_sync_test.exe || (echo ERROR: practice_ini_sync_test did not build & exit /b 1)
build\practice_ini_sync_test.exe || (echo ERROR: practice_ini_sync_test failed & exit /b 1)
copy /y "..\..\data\boss-action-record.tsv" "Nioh3Training_action_records.tsv" >nul || exit /b 1
echo built %~dp0Nioh3Training.asi
exit /b 0
