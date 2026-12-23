@echo off
rem Nioh3Frames.dll - the Frames tool (service "frames", shared/abi/frames_abi.h). Offline build. No install.
call "%~dp0..\..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -Wall "%~dp0tests\frames_calc_test.c" -o "%~dp0build\frames_calc_test.exe" || (echo ERROR: frames_calc_test did not build & exit /b 1)
"%~dp0build\frames_calc_test.exe" || (echo ERROR: frames_calc_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall "%~dp0frames.c" -o "%~dp0build\Nioh3Frames.dll" || exit /b 1
echo built %~dp0build\Nioh3Frames.dll
exit /b 0
