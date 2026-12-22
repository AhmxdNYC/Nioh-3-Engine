@echo off
rem Nioh3GameState.dll - the GameState tool (service "gamestate", shared/abi/gamestate_abi.h). Offline build. No install.
rem Checks: the pure rules, the byte patterns on the game dumps, then the DLL itself on fake game memory and on the dumps' code.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
py -m ziglang cc -target x86_64-windows-gnu -Wall -Wextra "%~dp0tests\gamestate_calc_test.c" -o "%~dp0build\gamestate_calc_test.exe"
if errorlevel 1 (echo ERROR: gamestate_calc_test did not build & exit /b 1)
"%~dp0build\gamestate_calc_test.exe"
if errorlevel 1 (echo ERROR: gamestate_calc_test failed & exit /b 1)
rem what the mods read (common/game_menu.h) against what the menustate service answered on the same samples, and the tool missing
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -Wall -Wextra "%~dp0tests\game_menu_test.c" -o "%~dp0build\game_menu_test.exe"
if errorlevel 1 (echo ERROR: game_menu_test did not build & exit /b 1)
"%~dp0build\game_menu_test.exe"
if errorlevel 1 (echo ERROR: game_menu_test failed & exit /b 1)
rem what the mod menu does with a sample (common/game_gate_calc.h) against its old rule; the tool missing or silent
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -std=c++17 -Wall -Wextra -Wno-unused-function "%~dp0tests\game_gate_test.cpp" -o "%~dp0build\game_gate_test.exe"
if errorlevel 1 (echo ERROR: game_gate_test did not build & exit /b 1)
"%~dp0build\game_gate_test.exe"
if errorlevel 1 (echo ERROR: game_gate_test failed & exit /b 1)
py -I tests\gamestate_patterns_test.py
if errorlevel 1 (echo ERROR: gamestate_patterns_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function "%~dp0gamestate.c" -o "%~dp0build\Nioh3GameState.dll"
if errorlevel 1 exit /b 1
py -m ziglang cc -target x86_64-windows-gnu -fms-extensions -Wall "%~dp0tests\gamestate_harness.c" -o "%~dp0build\gamestate_harness.exe"
if errorlevel 1 (echo ERROR: gamestate_harness did not build & exit /b 1)
"%~dp0build\gamestate_harness.exe" "%~dp0build\Nioh3GameState.dll" "D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe" "D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe" "D:\nioh3-re\exe-baseline-pre-dlc2-e22c4a63\Nioh3.dump.exe"
if errorlevel 1 (echo ERROR: gamestate_harness failed & exit /b 1)
echo built %~dp0build\Nioh3GameState.dll
exit /b 0
