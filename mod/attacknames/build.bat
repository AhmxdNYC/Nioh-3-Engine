@echo off
rem Nioh3AttackNames.dll - Attack Names (a mod of its own; it hooks nothing itself). Offline build. No install.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
rem the naming and list rules, the settings against manifest.ini and the shipped ini, the drawing at every size
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O1 -UNDEBUG -Wall -Wno-unused-function tests\an_calc_test.c -o build\an_calc_test.exe -lgdi32 || (echo ERROR: an_calc_test did not build & exit /b 1)
build\an_calc_test.exe . || (echo ERROR: an_calc_test failed & exit /b 1)
rem its places in the game's code, on the game dumps
py -I tests\an_patterns_test.py || (echo ERROR: an_patterns_test failed & exit /b 1)
set CXF=-target x86_64-windows-gnu -mcx16 -fms-extensions -fno-exceptions -Xclang -fasync-exceptions -std=c++17 -Wall -Wno-unused-function -Wno-implicit-function-declaration
rem the whole mod with stand-in tools: a fight, the key, the ini, and every partner missing
py -m ziglang c++ %CXF% -O1 -UNDEBUG tests\an_mod_test.cpp -o build\an_mod_test.exe -lgdi32 || (echo ERROR: an_mod_test did not build & exit /b 1)
build\an_mod_test.exe || (echo ERROR: an_mod_test failed & exit /b 1)
py -m ziglang c++ %CXF% -shared -O2 -fvisibility=hidden attacknames.cpp -o build\Nioh3AttackNames.dll -lgdi32
set RC=%ERRORLEVEL%
if not %RC%==0 exit /b %RC%
echo built %~dp0build\Nioh3AttackNames.dll
exit /b 0
