@echo off
rem Nioh3Trips.dll - the Arena Trip tool (tools plan batch C). Same zig/clang target as Nioh3Training / Nioh3DarkRealm.
call "%~dp0..\..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
rem pure decisions first: pose pick, arena hold / release, travel arrival, trip state machine, cover settle
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -Wall tests/trips_calc_test.c -o build/trips_calc_test.exe || (echo ERROR: trips_calc_test did not build & exit /b 1)
build\trips_calc_test.exe || (echo ERROR: trips_calc_test failed & exit /b 1)
rem all game addresses looked up ahead on a worker thread: same answers as first use, shared between DLLs, a miss is looked for again
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function ../../common/tests/addr_ahead_test.c -o build/addr_ahead_test.exe || (echo ERROR: addr_ahead_test did not build & exit /b 1)
build\addr_ahead_test.exe || (echo ERROR: addr_ahead_test failed & exit /b 1)
rem the trip state other mods wait on (N3CTX_TRIP_KEEPGEAR): the rules, then the whole tool with no Training attached
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/trips_keepgear_test.c -o build/trips_keepgear_test.exe -lgdi32 || (echo ERROR: trips_keepgear_test did not build & exit /b 1)
build\trips_keepgear_test.exe || (echo ERROR: trips_keepgear_test failed & exit /b 1)
rem the Return object: its button and its floor (pure), then the whole tool with no Training: owner gone, no menu, a load, the game's own boxes
py -m ziglang cc -target x86_64-windows-gnu -Wall tests/trips_session_test.c -o build/trips_session_test.exe || (echo ERROR: trips_session_test did not build & exit /b 1)
build\trips_session_test.exe || (echo ERROR: trips_session_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -Wall tests/gate_zone_test.c -o build/gate_zone_test.exe || (echo ERROR: gate_zone_test did not build & exit /b 1)
build\gate_zone_test.exe || (echo ERROR: gate_zone_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -Wall tests/gate_ground_test.c -o build/gate_ground_test.exe || (echo ERROR: gate_ground_test did not build & exit /b 1)
build\gate_ground_test.exe || (echo ERROR: gate_ground_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/trips_gate_test.c -o build/trips_gate_test.exe -lgdi32 || (echo ERROR: trips_gate_test did not build & exit /b 1)
build\trips_gate_test.exe || (echo ERROR: trips_gate_test failed & exit /b 1)
py -I tests/trips_gate_patterns_test.py || (echo ERROR: trips_gate_patterns_test failed & exit /b 1)
rem Picture Scrolls: the temporary map, the empty arena, the save hold, every way out, on a made-up game
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/trips_scroll_test.c -o build/trips_scroll_test.exe -lgdi32 || (echo ERROR: trips_scroll_test did not build & exit /b 1)
build\trips_scroll_test.exe || (echo ERROR: trips_scroll_test failed & exit /b 1)
rem the save before a run, none inside, the one at home: every mode, every way out
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/trips_saves_test.c -o build/trips_saves_test.exe -lgdi32 || (echo ERROR: trips_saves_test did not build & exit /b 1)
build\trips_saves_test.exe || (echo ERROR: trips_saves_test failed & exit /b 1)
rem a boss by his character, and the start into the Battlefield of Carnage
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/trips_boss_test.c -o build/trips_boss_test.exe -lgdi32 || (echo ERROR: trips_boss_test did not build & exit /b 1)
build\trips_boss_test.exe || (echo ERROR: trips_boss_test failed & exit /b 1)
rem a run with another character: held, copied, compared; every way out, every way to be cut off (made-up saves in a temp folder)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/trips_run_test.c -o build/trips_run_test.exe -lgdi32 || (echo ERROR: trips_run_test did not build & exit /b 1)
build\trips_run_test.exe || (echo ERROR: trips_run_test failed & exit /b 1)
rem another place of the same world, loaded ahead: the rules, the hooks, whole swaps on a made-up game, then every game version we have a dump of
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/trips_ahead_test.c -o build/trips_ahead_test.exe -lgdi32 || (echo ERROR: trips_ahead_test did not build & exit /b 1)
build\trips_ahead_test.exe D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe D:\nioh3-re\exe-baseline-pre-dlc2-e22c4a63\Nioh3.dump.exe || (echo ERROR: trips_ahead_test failed & exit /b 1)
rem the way out of a run without the title screen: every call it needs is found on every game version we have a dump of, and one changed byte is "not there"
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/trips_own_load_test.c -o build/trips_own_load_test.exe || (echo ERROR: trips_own_load_test did not build & exit /b 1)
build\trips_own_load_test.exe D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe D:\nioh3-re\exe-baseline-pre-dlc2-e22c4a63\Nioh3.dump.exe || (echo ERROR: trips_own_load_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/trips_script_room_test.c -o build/trips_script_room_test.exe || (echo ERROR: trips_script_room_test did not build & exit /b 1)
build\trips_script_room_test.exe D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe D:\nioh3-re\exe-baseline-pre-dlc2-e22c4a63\Nioh3.dump.exe || (echo ERROR: trips_script_room_test failed & exit /b 1)
rem which "mission cleared" calls are skipped in a trip (shared with Boss Matches), and that nothing of the player's own is
py -m ziglang cc -target x86_64-windows-gnu -O2 -Wall ../../common/tests/clear_guard_test.c -o build/clear_guard_test.exe || (echo ERROR: clear_guard_test did not build & exit /b 1)
build\clear_guard_test.exe || (echo ERROR: clear_guard_test failed & exit /b 1)
rem the save backups the game writes besides: all found, or nothing starts (made-up exe, then every version we have a dump of; no dump = skipped)
py -m ziglang cc -target x86_64-windows-gnu -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function ../../common/tests/writer_calls_test.c -o build/writer_calls_test.exe || (echo ERROR: writer_calls_test did not build & exit /b 1)
rem the game dumps for the tests: NIOH3_DUMPS (a dump missing there fails), or \nioh3-re on this drive (missing: "SKIPPED: ..."), common\tests\dump_file.h
set "DUMP_DIR=%NIOH3_DUMPS%"
if not defined DUMP_DIR set "DUMP_DIR=%~d0\nioh3-re"
build\writer_calls_test.exe "%DUMP_DIR%\exe-dlc3-30101\Nioh3.dump.exe" "%DUMP_DIR%\exe-dlc2-30002\Nioh3.dump.exe" "%DUMP_DIR%\exe-dlc2-day1\Nioh3.dump.exe" "%DUMP_DIR%\exe-baseline-pre-dlc2-e22c4a63\Nioh3.dump.exe" || (echo ERROR: writer_calls_test failed & exit /b 1)
rem the game's own "a save is under way": found on every version we have a dump of, one changed byte is "not there" and the fixed times stay
py -m ziglang cc -target x86_64-windows-gnu -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/trips_save_job_test.c -o build/trips_save_job_test.exe || (echo ERROR: trips_save_job_test did not build & exit /b 1)
build\trips_save_job_test.exe "%DUMP_DIR%\exe-dlc3-30101\Nioh3.dump.exe" "%DUMP_DIR%\exe-dlc2-30002\Nioh3.dump.exe" "%DUMP_DIR%\exe-dlc2-day1\Nioh3.dump.exe" "%DUMP_DIR%\exe-baseline-pre-dlc2-e22c4a63\Nioh3.dump.exe" || (echo ERROR: trips_save_job_test failed & exit /b 1)
rem the gear guards on the real game code of every version we have a dump of (nothing runs; no dump = skipped)
rem (fixed low address: a dump goes to the address the game had, and Windows can put the test itself there)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/trips_guard_dump_test.c -o build/trips_guard_dump_test.exe -lgdi32 -Wl,--no-dynamicbase -Wl,--image-base,0x10000000 || (echo ERROR: trips_guard_dump_test did not build & exit /b 1)
for %%d in (exe-dlc3-30101 exe-dlc2-30002 exe-dlc2-day1 exe-baseline-pre-dlc2-e22c4a63) do (
    build\trips_guard_dump_test.exe "%DUMP_DIR%\%%d\Nioh3.dump.exe" || (echo ERROR: trips_guard_dump_test failed on %%d & exit /b 1)
)
rem a run goes on in another arena: loaded ahead, under a fade, on another map, and every way it does not come
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/trips_move_test.c -o build/trips_move_test.exe -lgdi32 || (echo ERROR: trips_move_test did not build & exit /b 1)
build\trips_move_test.exe || (echo ERROR: trips_move_test failed & exit /b 1)
rem the entry loading screen names the mode being loaded (Boss Rush / Boss Match / Training): mode -> lines, unknown names, long names
py -m ziglang cc -target x86_64-windows-gnu -mcx16 tests/trip_label_test.c -o build/trip_label_test.exe || (echo ERROR: trip_label_test did not build & exit /b 1)
build\trip_label_test.exe || (echo ERROR: trip_label_test failed & exit /b 1)
rem the load tip page: the bytes written, every refusal, the player's switch and the cover's permission, with and without the overlay
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/trips_tip_test.c -o build/trips_tip_test.exe -lgdi32 || (echo ERROR: trips_tip_test did not build & exit /b 1)
build\trips_tip_test.exe || (echo ERROR: trips_tip_test failed & exit /b 1)
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -O2 -std=c++17 -Wall tests/trips_tip_thunk_test.cpp -o build/trips_tip_thunk_test.exe || (echo ERROR: trips_tip_thunk_test did not build & exit /b 1)
build\trips_tip_thunk_test.exe || (echo ERROR: trips_tip_thunk_test failed & exit /b 1)
rem a fight starts again: what the player gets back and what stays, on a made-up game; then that every game version's code is found
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/trips_refill_test.c -o build/trips_refill_test.exe -lgdi32 || (echo ERROR: trips_refill_test did not build & exit /b 1)
build\trips_refill_test.exe || (echo ERROR: trips_refill_test failed & exit /b 1)
rem Fight again itself, with elixirs and ammo
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/trips_again_test.c -o build/trips_again_test.exe -lgdi32 || (echo ERROR: trips_again_test did not build & exit /b 1)
build\trips_again_test.exe || (echo ERROR: trips_again_test failed & exit /b 1)
py -I tests\player_refill_patterns_test.py || (echo ERROR: player_refill_patterns_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall trips.c -o build\Nioh3Trips.dll -lgdi32 || exit /b 1
echo built %~dp0build\Nioh3Trips.dll
exit /b 0
