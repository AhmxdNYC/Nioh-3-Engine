@echo off
rem Nioh3ArtsProficiency.dll (TASK #197465). Offline build. No install. Batch F: no Training (Core v4 tick, own tracker).
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
rem what this mod's own manifest.ini has to say (that it parses is the core's test)
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -Wall ../common/tests/ap_track_test.c -o build/ap_track_test.exe || (echo ERROR: ap_track_test did not build & exit /b 1)
build\ap_track_test.exe || (echo ERROR: ap_track_test failed & exit /b 1)
echo ap_track_test: PASS
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -Wall tests/ap_fx_test.c -o build/ap_fx_test.exe || (echo ERROR: ap_fx_test did not build & exit /b 1)
build\ap_fx_test.exe || (echo ERROR: ap_fx_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=gnu11 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/ap_fx_walk_test.c -o build/ap_fx_walk_test.exe || (echo ERROR: ap_fx_walk_test did not build & exit /b 1)
build\ap_fx_walk_test.exe || (echo ERROR: ap_fx_walk_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall "%~dp0artsproficiency.c" -o "%~dp0build\Nioh3ArtsProficiency.dll" -lgdi32 -lmsimg32 -lole32 || exit /b 1
echo built %~dp0build\Nioh3ArtsProficiency.dll
exit /b 0
