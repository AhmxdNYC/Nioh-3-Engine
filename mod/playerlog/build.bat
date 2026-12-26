@echo off
rem Nioh3PlayerLog.dll (TASK #197465). Offline build. No install. Batch F: no Training (Core v4 tick, common/mod_tick.h).
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
rem what this mod's own manifest.ini has to say (that it parses is the core's test)
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
for %%T in (player_clock_test player_speed_test player_log_cap_test player_log_files_test player_log_write_test) do (
  py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O2 tests/%%T.c -o build/%%T.exe || (echo ERROR: %%T did not build & exit /b 1)
  build\%%T.exe || (echo ERROR: %%T failed & exit /b 1)
)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall "%~dp0playerlog.c" -o "%~dp0build\Nioh3PlayerLog.dll" -lgdi32 -lmsimg32 -lole32 || exit /b 1
echo built %~dp0build\Nioh3PlayerLog.dll
exit /b 0
