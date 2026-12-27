@echo off
rem Nioh3Bosses.dll - the Bosses tool (hidden; Mods\Tools\Bosses\, manifest Tool=1): boss registry, boss HP bar, boss summon.
rem Steps: unit tests for the pure logic (slots, events, catalogue; inline fixtures, so another module's data never rebuilds this
rem tool, rule 12; pass a table path to the test exes by hand to run them on the real files), the DLL. Offline build. No install.
call "%~dp0..\..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
py -m ziglang cc -O2 -Wall tests\bosses_calc_test.c -o build\bosses_calc_test.exe || exit /b 1
build\bosses_calc_test.exe || exit /b 1
py -m ziglang cc -O1 -Wall tests\rules_calc_test.c -o build\rules_calc_test.exe || exit /b 1
build\rules_calc_test.exe || exit /b 1
py -m ziglang cc -O2 -UNDEBUG -Wall tests\enemies_calc_test.c -o build\enemies_calc_test.exe || exit /b 1
build\enemies_calc_test.exe || exit /b 1
py -m ziglang c++ -std=c++17 -O1 -Wall -Wno-nullability-completeness tests\boss_catalog_test.cpp -o build\boss_catalog_test.exe || exit /b 1
build\boss_catalog_test.exe || exit /b 1
rem a boss the running game does not have: the mission and character lookups on made-up tables
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -fms-extensions -Xclang -fasync-exceptions -Wall ..\..\common\tests\missing_boss_test.c -o build\missing_boss_test.exe || exit /b 1
build\missing_boss_test.exe || exit /b 1
rem which DLC a character or a scroll arena belongs to, and when it is shut
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -fms-extensions -Xclang -fasync-exceptions -Wall ..\..\common\tests\dlc_own_test.c -o build\dlc_own_test.exe || exit /b 1
build\dlc_own_test.exe || exit /b 1
rem the unpacked code of three game versions, where this PC has it
rem the game dumps for the tests: NIOH3_DUMPS (a dump missing there fails), or \nioh3-re on this drive (missing: "SKIPPED: ..."), common\tests\dump_file.h
set "DUMP_DIR=%NIOH3_DUMPS%"
if not defined DUMP_DIR set "DUMP_DIR=%~d0\nioh3-re"
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O2 -fms-extensions -Xclang -fasync-exceptions -w tests\enemies_dump_test.c -o build\enemies_dump_test.exe || exit /b 1
for %%d in (exe-dlc3-30101 exe-dlc2-30002 exe-dlc2-day1 exe-baseline-pre-dlc2-e22c4a63) do build\enemies_dump_test.exe "%DUMP_DIR%\%%d\Nioh3.dump.exe" || exit /b 1
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall bosses.c -o build\Nioh3Bosses.dll
set RC=%ERRORLEVEL%
if not %RC%==0 exit /b %RC%
echo built %~dp0build\Nioh3Bosses.dll
exit /b 0
