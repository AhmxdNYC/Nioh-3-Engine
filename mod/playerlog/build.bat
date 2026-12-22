@echo off
rem Nioh3PlayerLog.dll (TASK #197465). Offline build. No install. Batch F: no Training (Core v4 tick, common/mod_tick.h).
setlocal
cd /d "%~dp0"
if not exist build mkdir build
for %%T in (player_clock_test player_speed_test player_log_cap_test player_log_files_test) do (
  py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O2 tests/%%T.c -o build/%%T.exe
  if errorlevel 1 (echo ERROR: %%T did not build & exit /b 1)
  build\%%T.exe
  if errorlevel 1 (echo ERROR: %%T failed & exit /b 1)
)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall "%~dp0playerlog.c" -o "%~dp0build\Nioh3PlayerLog.dll" -lgdi32 -lmsimg32 -lole32
if errorlevel 1 exit /b 1
echo built %~dp0build\Nioh3PlayerLog.dll
exit /b 0
