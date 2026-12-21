@echo off
rem Nioh3ArtsProficiency.dll (TASK #197465). Offline build. No install. Batch F: no Training (Core v4 tick, own tracker).
setlocal
cd /d "%~dp0"
if not exist build mkdir build
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -Wall ../common/tests/ap_track_test.c -o build/ap_track_test.exe
if errorlevel 1 (echo ERROR: ap_track_test did not build & exit /b 1)
build\ap_track_test.exe
if errorlevel 1 (echo ERROR: ap_track_test failed & exit /b 1)
echo ap_track_test: PASS
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -Wall ../common/tests/own_ini_test.c -o build/own_ini_test.exe
if errorlevel 1 (echo ERROR: own_ini_test did not build & exit /b 1)
build\own_ini_test.exe
if errorlevel 1 (echo ERROR: own_ini_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall "%~dp0artsproficiency.c" -o "%~dp0build\Nioh3ArtsProficiency.dll" -lgdi32 -lmsimg32 -lole32
if errorlevel 1 exit /b 1
echo built %~dp0build\Nioh3ArtsProficiency.dll
exit /b 0
