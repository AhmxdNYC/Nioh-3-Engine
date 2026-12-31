@echo off
rem Nioh3Weather.dll - standalone Weather & Time of Day module. Offline build. No install.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
rem the service other mods borrow the weather with (weather.c itself, a made-up sky and clock)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O1 -UNDEBUG -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function "%~dp0tests\hold_test.c" -o "%~dp0build\hold_test.exe" || exit /b 1
"%~dp0build\hold_test.exe" || exit /b 1
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall "%~dp0weather.c" -o "%~dp0build\Nioh3Weather.dll"
set RC=%ERRORLEVEL%
if not %RC%==0 exit /b %RC%
echo built %~dp0build\Nioh3Weather.dll
exit /b 0
