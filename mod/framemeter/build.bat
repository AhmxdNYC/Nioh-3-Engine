@echo off
rem Nioh3FrameMeter.dll (TASK #196146). Offline build. No install.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
pushd "%~dp0..\Nioh3Training"
py -m ziglang cc -target x86_64-windows-gnu -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall "%~dp0framemeter.c" -o "%~dp0build\Nioh3FrameMeter.dll" -lgdi32 -lmsimg32 -lole32
set RC=%ERRORLEVEL%
popd
if not %RC%==0 exit /b %RC%
echo built %~dp0build\Nioh3FrameMeter.dll
exit /b 0
