@echo off
rem Nioh3HeavierMovement.dll - Heavier Movement (a mod of its own). Offline build. No install.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
rem the rows against hm_unproven.h and the shipped ini
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
rem the arithmetic: jumps and long falls, step by step
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -O1 -UNDEBUG -Wall tests/hm_calc_test.c -o build/hm_calc_test.exe || (echo ERROR: hm_calc_test did not build & exit /b 1)
build\hm_calc_test.exe || (echo ERROR: hm_calc_test failed & exit /b 1)
rem its places in the game's code, on the game dumps
py -I "%~dp0tests\hm_patterns_test.py" || (echo ERROR: hm_patterns_test failed & exit /b 1)
set CF=-target x86_64-windows-gnu -mcx16 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function
rem the whole mod with a stand-in gravity step: who is changed, who is not, on, off, online
py -m ziglang cc %CF% -O1 -UNDEBUG tests/hm_mod_test.c -o build/hm_mod_test.exe || (echo ERROR: hm_mod_test did not build & exit /b 1)
build\hm_mod_test.exe || (echo ERROR: hm_mod_test failed & exit /b 1)
py -m ziglang cc %CF% -shared -O2 "%~dp0heaviermove.c" -o "%~dp0build\Nioh3HeavierMovement.dll" || exit /b 1
echo built %~dp0build\Nioh3HeavierMovement.dll
exit /b 0
