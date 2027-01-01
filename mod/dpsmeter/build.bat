@echo off
rem Nioh3DpsMeter.dll (TASK #197455; tools batch B: a user of the Combat tool and Core's tick, no host). Offline build. No install.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
rem what this mod's own manifest.ini has to say (that it parses is the core's test)
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
rem the panel stands beside the open mod menu (common/panel_beside.h, shared by all panels that are windows)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -fms-extensions -Wall "%~dp0..\common\tests\panel_beside_test.c" -o "%~dp0build\panel_beside_test.exe" -lgdi32 -lmsimg32 || (echo ERROR: panel_beside_test did not build & exit /b 1)
"%~dp0build\panel_beside_test.exe" || (echo ERROR: panel_beside_test failed & exit /b 1)
rem the meter's pure logic (dpsmeter/dps_meter.h) and the loaded-is-on rule (shared/meter_onoff_calc.h)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -fms-extensions -Wall "%~dp0..\common\tests\overlay_place_test.c" -o "%~dp0build\overlay_place_test.exe" -lgdi32 -lmsimg32 || (echo ERROR: overlay_place_test did not build & exit /b 1)
"%~dp0build\overlay_place_test.exe" || (echo ERROR: overlay_place_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG "%~dp0tests\dps_meter_test.c" -o "%~dp0build\dps_meter_test.exe" || (echo ERROR: dps_meter_test did not build & exit /b 1)
"%~dp0build\dps_meter_test.exe" "%~dp0manifest.ini" || (echo ERROR: dps_meter_test failed & exit /b 1)
rem what a hit counts for, through the DLL's own source: Your damage x100 (Shift + J) is in it
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O1 -UNDEBUG -fms-extensions -Xclang -fasync-exceptions -w "%~dp0tests\dps_boost_test.c" -o "%~dp0build\dps_boost_test.exe" -lgdi32 -lmsimg32 -lole32 || (echo ERROR: dps_boost_test did not build & exit /b 1)
"%~dp0build\dps_boost_test.exe" || (echo ERROR: dps_boost_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 "%~dp0..\shared\tests\meter_onoff_test.c" -o "%~dp0build\meter_onoff_test.exe" || (echo ERROR: meter_onoff_test did not build & exit /b 1)
"%~dp0build\meter_onoff_test.exe" || (echo ERROR: meter_onoff_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall "%~dp0dpsmeter.c" -o "%~dp0build\Nioh3DpsMeter.dll" -lgdi32 -lmsimg32 -lole32
set RC=%ERRORLEVEL%
if not %RC%==0 exit /b %RC%
echo built %~dp0build\Nioh3DpsMeter.dll
exit /b 0
