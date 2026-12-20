@echo off
rem Nioh3Trips.dll - the Arena Trip tool (tools plan batch C). Same zig/clang target as Nioh3Training / Nioh3DarkRealm.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
rem pure decisions first: pose pick, arena hold / release, travel arrival, trip state machine, cover settle
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -Wall tests/trips_calc_test.c -o build/trips_calc_test.exe
if errorlevel 1 (echo ERROR: trips_calc_test did not build & exit /b 1)
build\trips_calc_test.exe
if errorlevel 1 (echo ERROR: trips_calc_test failed & exit /b 1)
rem the entry loading screen names the mode being loaded (Boss Rush / Boss Match / Training): mode -> lines, unknown names, long names
py -m ziglang cc -target x86_64-windows-gnu -mcx16 tests/trip_label_test.c -o build/trip_label_test.exe
if errorlevel 1 (echo ERROR: trip_label_test did not build & exit /b 1)
build\trip_label_test.exe
if errorlevel 1 (echo ERROR: trip_label_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall trips.c -o build\Nioh3Trips.dll -lgdi32
if errorlevel 1 exit /b 1
echo built %~dp0build\Nioh3Trips.dll
exit /b 0
