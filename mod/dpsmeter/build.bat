@echo off
rem Nioh3DpsMeter.dll (TASK #197455). Offline build. No install.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
pushd "%~dp0..\Nioh3Training"
py -m ziglang cc -target x86_64-windows-gnu -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -DN3_MH_DPS "%~dp0dpsmeter.c" "%~dp0..\meterhost\meterhost.c" -o "%~dp0build\Nioh3DpsMeter.dll" -lgdi32 -lmsimg32 -lole32
set RC=%ERRORLEVEL%
popd
if not %RC%==0 exit /b %RC%
echo built %~dp0build\Nioh3DpsMeter.dll
exit /b 0
