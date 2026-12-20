@echo off
rem Nioh3TokoyamiWatch.dll (TASK #197465). Offline build. No install. Batch F: no Training (Core v4 tick, common/mod_tick.h).
setlocal
cd /d "%~dp0"
if not exist build mkdir build
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG tests/tokoyami_watch_test.c -o build/tokoyami_watch_test.exe
if errorlevel 1 (echo ERROR: tokoyami_watch_test did not build & exit /b 1)
build\tokoyami_watch_test.exe
if errorlevel 1 (echo ERROR: tokoyami_watch_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall "%~dp0tokoyamiwatch.c" -o "%~dp0build\Nioh3TokoyamiWatch.dll" -lgdi32 -lmsimg32 -lole32
if errorlevel 1 exit /b 1
echo built %~dp0build\Nioh3TokoyamiWatch.dll
exit /b 0
