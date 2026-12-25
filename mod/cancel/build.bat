@echo off
rem Nioh3Cancel.dll - Cancel (a mod of its own). Offline build. No install.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
rem the rows against the code and the shipped ini
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
rem the rules without the game
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -O1 -UNDEBUG -Wall tests/cn_calc_test.c -o build/cn_calc_test.exe || (echo ERROR: cn_calc_test did not build & exit /b 1)
build\cn_calc_test.exe || (echo ERROR: cn_calc_test failed & exit /b 1)
rem its places in the game's code, on the game dumps
py -I "%~dp0tests\cn_patterns_test.py" || (echo ERROR: cn_patterns_test failed & exit /b 1)
set CF=-target x86_64-windows-gnu -mcx16 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function
rem the whole mod on the game's own key scan from the dumps: every switch, player and enemy, off, paused, the other Cancel mod
py -m ziglang cc %CF% -O1 -UNDEBUG tests/cn_dump_test.c -o build/cn_dump_test.exe || (echo ERROR: cn_dump_test did not build & exit /b 1)
py -I "%~dp0tests\cn_dump_test.py" build\cn_dump_test.exe || (echo ERROR: cn_dump_test failed & exit /b 1)
py -m ziglang cc %CF% -shared -O2 "%~dp0cancel.c" -o "%~dp0build\Nioh3Cancel.dll" || exit /b 1
echo built %~dp0build\Nioh3Cancel.dll
exit /b 0
