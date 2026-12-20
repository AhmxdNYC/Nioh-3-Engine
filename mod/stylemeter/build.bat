@echo off
rem Nioh3StyleMeter.dll (TASK #196044). The rank atlas incbin is relative to mod/Nioh3Training.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
rem human 2026-12-19: loaded = on, the Mods page is the only on/off (shared/meter_onoff_calc.h; also used by DpsMeter and the frame meter)
py -m ziglang cc -target x86_64-windows-gnu "%~dp0..\shared\tests\meter_onoff_test.c" -o "%~dp0build\meter_onoff_test.exe"
if errorlevel 1 (echo ERROR: meter_onoff_test did not build & exit /b 1)
"%~dp0build\meter_onoff_test.exe"
if errorlevel 1 (echo ERROR: meter_onoff_test failed & exit /b 1)
pushd "%~dp0..\Nioh3Training"
py -m ziglang cc -target x86_64-windows-gnu -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -DN3_MH_STYLE "%~dp0stylemeter.c" "%~dp0..\meterhost\meterhost.c" -o "%~dp0build\Nioh3StyleMeter.dll" -lgdi32 -lmsimg32 -lole32
set RC=%ERRORLEVEL%
popd
if not %RC%==0 exit /b %RC%
echo built %~dp0build\Nioh3StyleMeter.dll
exit /b 0
