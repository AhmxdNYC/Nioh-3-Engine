@echo off
rem Nioh3Jumpscare.dll - standalone Jumpscare side mod (off until [Jumpscare] Enabled=1). Offline build. No install.
rem Steps: unit tests for the pure logic, the DLL, then the any-build pattern proof on both game dumps (skipped when the
rem dumps are not on this machine). Pass a dump folder root as %1 to override D:\nioh3-re.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
set DUMPS=%~1
if "%DUMPS%"=="" set DUMPS=D:\nioh3-re
rem what this mod's own manifest.ini has to say (that it parses is the core's test)
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
py -m ziglang cc -O2 -Wall tests\jumpscare_calc_test.c -o build\jumpscare_calc_test.exe || exit /b 1
build\jumpscare_calc_test.exe || exit /b 1
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall "%~dp0jumpscare.c" -o "%~dp0build\Nioh3Jumpscare.dll"
set RC=%ERRORLEVEL%
if %RC%==0 py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O1 -fms-extensions -Xclang -fasync-exceptions -Wall "%~dp0tests\jumpscare_dump_test.c" -o "%~dp0build\jumpscare_dump_test.exe"
if %RC%==0 set RC=%ERRORLEVEL%
if not %RC%==0 exit /b %RC%
echo built %~dp0build\Nioh3Jumpscare.dll
if not exist "%DUMPS%\exe-dlc2-30002\Nioh3.dump.exe" ( echo pattern tests skipped: no dumps under %DUMPS% & exit /b 0 )
set NEWEST=
if exist "%DUMPS%\exe-dlc3-30101\Nioh3.dump.exe" set NEWEST="%DUMPS%\exe-dlc3-30101\Nioh3.dump.exe"
build\jumpscare_dump_test.exe %NEWEST% "%DUMPS%\exe-dlc2-30002\Nioh3.dump.exe" "%DUMPS%\exe-dlc2-day1\Nioh3.dump.exe" || exit /b 1
rem the shared pattern table proof (Nioh3Training/tests/test_anybuild_patterns.py, which also covers jumpscare.c) runs in the shared
rem table's own build, not here (rule 12)
exit /b 0
