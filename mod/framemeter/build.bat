@echo off
rem Nioh3FrameMeter.dll (TASK #196146; tools batch B: a user of the Frames / Combat tools and Core's tick, no host). Offline build. No install.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
rem its own settings file and the one-time move out of Training's [Practice] (frame_meter/fm_settings_calc.h)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -Wall "%~dp0tests\fm_settings_test.c" -o "%~dp0build\fm_settings_test.exe"
if errorlevel 1 (echo ERROR: fm_settings_test did not build & exit /b 1)
"%~dp0build\fm_settings_test.exe"
if errorlevel 1 (echo ERROR: fm_settings_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -Wall "%~dp0tests\fm_pages_test.c" -o "%~dp0build\fm_pages_test.exe"
if errorlevel 1 (echo ERROR: fm_pages_test did not build & exit /b 1)
"%~dp0build\fm_pages_test.exe"
if errorlevel 1 (echo ERROR: fm_pages_test failed & exit /b 1)
rem the production frame meter renderer (frame_meter_draw.h) on offline DIBs, with the meter's own settings (fm_settings_calc.h);
rem was run from Training's run_frame_meter_draw.py (rule 12: the Frame Meter's test runs in the Frame Meter's build)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O2 -UNDEBUG -fms-extensions -Wall "%~dp0tests\frame_meter_draw_test.c" -o "%~dp0build\frame_meter_draw_test.exe" -lgdi32 -lmsimg32
if errorlevel 1 (echo ERROR: frame_meter_draw_test did not build & exit /b 1)
pushd "%~dp0build"
"%~dp0build\frame_meter_draw_test.exe" --check-only
set RC=%ERRORLEVEL%
popd
if not %RC%==0 (echo ERROR: frame_meter_draw_test failed & exit /b 1)
rem the Frame Meter's unit tests (were in Training's tests folder; rule 12): state, Ki, counts, position, Negative Ki meter, ini keys
py -I "%~dp0tests\run_frame_meter_draw.py"
if errorlevel 1 (echo ERROR: run_frame_meter_draw failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall "%~dp0framemeter.c" -o "%~dp0build\Nioh3FrameMeter.dll" -lgdi32 -lmsimg32 -lole32
set RC=%ERRORLEVEL%
if not %RC%==0 exit /b %RC%
echo built %~dp0build\Nioh3FrameMeter.dll
exit /b 0
