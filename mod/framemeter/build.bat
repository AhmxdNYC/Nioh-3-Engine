@echo off
rem Nioh3FrameMeter.dll (TASK #196146). Offline build. No install.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
rem standalone meter host: the Ki-break grapple rule (common/kb_grapple_calc.h)
py -m ziglang cc -target x86_64-windows-gnu "%~dp0..\common\tests\kb_grapple_test.c" -o "%~dp0build\kb_grapple_test.exe"
if errorlevel 1 exit /b 1
"%~dp0build\kb_grapple_test.exe"
if errorlevel 1 exit /b 1
pushd "%~dp0..\Nioh3Training"
py -m ziglang cc -target x86_64-windows-gnu -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -DN3_MH_FRAME "%~dp0framemeter.c" "%~dp0..\meterhost\meterhost.c" -o "%~dp0build\Nioh3FrameMeter.dll" -lgdi32 -lmsimg32 -lole32
set RC=%ERRORLEVEL%
popd
if not %RC%==0 exit /b %RC%
echo built %~dp0build\Nioh3FrameMeter.dll
exit /b 0
