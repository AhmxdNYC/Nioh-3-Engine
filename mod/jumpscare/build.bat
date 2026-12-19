@echo off
rem Nioh3Jumpscare.dll - standalone Jumpscare side mod (off until [Jumpscare] Enabled=1). Offline build. No install.
rem Steps: unit tests for the pure logic, the DLL, then the any-build pattern proof on both game dumps (skipped when the
rem dumps are not on this machine). Pass a dump folder root as %1 to override D:\nioh3-re.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
set DUMPS=%~1
if "%DUMPS%"=="" set DUMPS=D:\nioh3-re
py -m ziglang cc -O2 -Wall tests\jumpscare_calc_test.c -o build\jumpscare_calc_test.exe || exit /b 1
build\jumpscare_calc_test.exe ..\Nioh3Training\Nioh3Training_arenas.tsv || exit /b 1
pushd "%~dp0..\Nioh3Training"
py -m ziglang cc -target x86_64-windows-gnu -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall "%~dp0jumpscare.c" -o "%~dp0build\Nioh3Jumpscare.dll"
set RC=%ERRORLEVEL%
if %RC%==0 py -m ziglang cc -target x86_64-windows-gnu -O1 -fms-extensions -Xclang -fasync-exceptions -Wall "%~dp0tests\jumpscare_dump_test.c" -o "%~dp0build\jumpscare_dump_test.exe"
if %RC%==0 set RC=%ERRORLEVEL%
popd
if not %RC%==0 exit /b %RC%
echo built %~dp0build\Nioh3Jumpscare.dll
if not exist "%DUMPS%\exe-dlc2-30002\Nioh3.dump.exe" ( echo pattern tests skipped: no dumps under %DUMPS% & exit /b 0 )
build\jumpscare_dump_test.exe "%DUMPS%\exe-dlc2-30002\Nioh3.dump.exe" "%DUMPS%\exe-dlc2-day1\Nioh3.dump.exe" || exit /b 1
py -I ..\Nioh3Training\tests\test_anybuild_patterns.py "%DUMPS%\exe-dlc2-30002\Nioh3.dump.exe" "%DUMPS%\exe-dlc2-day1\Nioh3.dump.exe" || exit /b 1
exit /b 0
