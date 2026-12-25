@echo off
rem Nioh3ModCombos.dll - Mod Combos (a mod of its own). Offline build. No install.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
rem the rows against the code and the shipped ini
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
set CF=-target x86_64-windows-gnu -mcx16 -fms-extensions -std=c11 -Wall -Wextra -Wno-unused-function -Wno-missing-field-initializers
rem the rules: all, one, a missing partner, this mod not there
py -m ziglang cc %CF% -O1 -UNDEBUG tests/mc_calc_test.c -o build/mc_calc_test.exe || (echo ERROR: mc_calc_test did not build & exit /b 1)
build\mc_calc_test.exe || (echo ERROR: mc_calc_test failed & exit /b 1)
py -m ziglang cc %CF% -shared -O2 "%~dp0modcombos.c" -o "%~dp0build\Nioh3ModCombos.dll" || exit /b 1
rem the DLL against a stand-in Core: its page, live switches, the ini, switched off
py -m ziglang cc %CF% -O1 -UNDEBUG tests/mc_dll_test.c -o build/mc_dll_test.exe || (echo ERROR: mc_dll_test did not build & exit /b 1)
build\mc_dll_test.exe build\Nioh3ModCombos.dll || (echo ERROR: mc_dll_test failed & exit /b 1)
echo built %~dp0build\Nioh3ModCombos.dll
exit /b 0
