@echo off
rem Nioh3Trips.dll - the Arena Trip tool (tools plan batch C). Same zig/clang target as Nioh3Training / Nioh3DarkRealm.
call "%~dp0..\..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
rem pure decisions first: pose pick, arena hold / release, travel arrival, trip state machine, cover settle
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -Wall tests/trips_calc_test.c -o build/trips_calc_test.exe || (echo ERROR: trips_calc_test did not build & exit /b 1)
build\trips_calc_test.exe || (echo ERROR: trips_calc_test failed & exit /b 1)
rem the trip state other mods wait on (N3CTX_TRIP_KEEPGEAR): the rules, then the whole tool with no Training attached
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/trips_keepgear_test.c -o build/trips_keepgear_test.exe -lgdi32 || (echo ERROR: trips_keepgear_test did not build & exit /b 1)
build\trips_keepgear_test.exe || (echo ERROR: trips_keepgear_test failed & exit /b 1)
rem the gear guards on the real game code of every version we have a dump of (nothing runs; no dump = skipped)
rem (fixed low address: a dump goes to the address the game had, and Windows can put the test itself there)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/trips_guard_dump_test.c -o build/trips_guard_dump_test.exe -lgdi32 -Wl,--no-dynamicbase -Wl,--image-base,0x10000000 || (echo ERROR: trips_guard_dump_test did not build & exit /b 1)
for %%d in (exe-dlc2-30002 exe-dlc2-day1 exe-baseline-pre-dlc2-e22c4a63) do (
    build\trips_guard_dump_test.exe "D:\nioh3-re\%%d\Nioh3.dump.exe" || (echo ERROR: trips_guard_dump_test failed on %%d & exit /b 1)
)
rem the entry loading screen names the mode being loaded (Boss Rush / Boss Match / Training): mode -> lines, unknown names, long names
py -m ziglang cc -target x86_64-windows-gnu -mcx16 tests/trip_label_test.c -o build/trip_label_test.exe || (echo ERROR: trip_label_test did not build & exit /b 1)
build\trip_label_test.exe || (echo ERROR: trip_label_test failed & exit /b 1)
rem the load tip page: the bytes written, every refusal, the player's switch and the cover's permission, with and without the overlay
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/trips_tip_test.c -o build/trips_tip_test.exe -lgdi32 || (echo ERROR: trips_tip_test did not build & exit /b 1)
build\trips_tip_test.exe || (echo ERROR: trips_tip_test failed & exit /b 1)
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -O2 -std=c++17 -Wall tests/trips_tip_thunk_test.cpp -o build/trips_tip_thunk_test.exe || (echo ERROR: trips_tip_thunk_test did not build & exit /b 1)
build\trips_tip_thunk_test.exe || (echo ERROR: trips_tip_thunk_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall trips.c -o build\Nioh3Trips.dll -lgdi32 || exit /b 1
echo built %~dp0build\Nioh3Trips.dll
exit /b 0
