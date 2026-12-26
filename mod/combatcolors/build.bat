@echo off
rem Nioh3CombatColors.dll. Offline build. No install.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
rem what this mod's own manifest.ini has to say (that it parses is the core's test)
py -I "%~dp0..\..\tools\gen_colors.py" --check || (echo ERROR: Mod Forge has an older list of colours & exit /b 1)
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
rem the shared colours (common/color_calc.h, color_live.h): the same numbers and colours as before they were shared
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -Wall ../common/tests/color_test.c -o build/color_test.exe || (echo ERROR: color_test did not build & exit /b 1)
build\color_test.exe || (echo ERROR: color_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -Wall tests/ap_fx_test.c -o build/ap_fx_test.exe || (echo ERROR: ap_fx_test did not build & exit /b 1)
build\ap_fx_test.exe || (echo ERROR: ap_fx_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -Wall -Wno-unused-function tests/ap_fx_source_test.c -o build/ap_fx_source_test.exe || (echo ERROR: ap_fx_source_test did not build & exit /b 1)
build\ap_fx_source_test.exe || (echo ERROR: ap_fx_source_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -Wall -Wno-unused-function tests/cc_look_test.c -o build/cc_look_test.exe || (echo ERROR: cc_look_test did not build & exit /b 1)
build\cc_look_test.exe || (echo ERROR: cc_look_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=gnu11 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function tests/ap_fx_walk_test.c -o build/ap_fx_walk_test.exe || (echo ERROR: ap_fx_walk_test did not build & exit /b 1)
build\ap_fx_walk_test.exe || (echo ERROR: ap_fx_walk_test failed & exit /b 1)
rem looks as codes, their file and the page (a stand-in clipboard; files under %%TEMP%%)
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -std=c++17 -Wall -Wno-unused-function -Wno-writable-strings tests/cc_codes_test.cpp -o build/cc_codes_test.exe || (echo ERROR: cc_codes_test did not build & exit /b 1)
build\cc_codes_test.exe || (echo ERROR: cc_codes_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall "%~dp0combatcolors.c" -o "%~dp0build\Nioh3CombatColors.dll" -lgdi32 -lmsimg32 -lole32 || exit /b 1
echo built %~dp0build\Nioh3CombatColors.dll
exit /b 0
