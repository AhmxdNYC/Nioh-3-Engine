@echo off
rem Nioh3SoftLock.dll - Soft Lock (a mod of its own). Offline build. No install.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
rem the rows against the code and the shipped ini
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
rem the rules: who a swing goes to, the turn, the pull
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -O1 -UNDEBUG -Wall tests/sl_calc_test.c -o build/sl_calc_test.exe || (echo ERROR: sl_calc_test did not build & exit /b 1)
build\sl_calc_test.exe || (echo ERROR: sl_calc_test failed & exit /b 1)
rem its places in the game's code, on the game dumps
py -I "%~dp0tests\sl_patterns_test.py" || (echo ERROR: sl_patterns_test failed & exit /b 1)
set CF=-target x86_64-windows-gnu -mcx16 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function
rem the whole mod with stand-ins for the game's functions: who is changed, who is not, everything back after each call, on, off, locked on, online
py -m ziglang cc %CF% -O1 -UNDEBUG tests/sl_mod_test.c -o build/sl_mod_test.exe || (echo ERROR: sl_mod_test did not build & exit /b 1)
build\sl_mod_test.exe || (echo ERROR: sl_mod_test failed & exit /b 1)
py -m ziglang cc %CF% -shared -O2 "%~dp0softlock.c" -o "%~dp0build\Nioh3SoftLock.dll" || exit /b 1
echo built %~dp0build\Nioh3SoftLock.dll
exit /b 0
