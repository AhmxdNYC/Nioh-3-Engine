@echo off
rem Nioh3Bosses.dll - the Bosses tool (hidden; Mods\Tools\Bosses\, manifest Tool=1): boss registry, boss HP bar, boss summon.
rem Steps: unit tests for the pure logic (slots, events, catalogue; inline fixtures, so another module's data never rebuilds this
rem tool, rule 12; pass a table path to the test exes by hand to run them on the real files), the DLL. Offline build. No install.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
py -m ziglang cc -O2 -Wall tests\bosses_calc_test.c -o build\bosses_calc_test.exe || exit /b 1
build\bosses_calc_test.exe || exit /b 1
py -m ziglang cc -O2 -UNDEBUG -Wall tests\enemies_calc_test.c -o build\enemies_calc_test.exe || exit /b 1
build\enemies_calc_test.exe || exit /b 1
py -m ziglang c++ -std=c++17 -O1 -Wall -Wno-nullability-completeness tests\boss_catalog_test.cpp -o build\boss_catalog_test.exe || exit /b 1
build\boss_catalog_test.exe || exit /b 1
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall bosses.c -o build\Nioh3Bosses.dll
set RC=%ERRORLEVEL%
if not %RC%==0 exit /b %RC%
echo built %~dp0build\Nioh3Bosses.dll
exit /b 0
