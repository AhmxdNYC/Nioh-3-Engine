@echo off
rem Nioh3Combat.dll - the Combat tool (tools plan batch A1). Offline build. No install.
rem Gates: the pure rules (combat_calc, the Boss Rush timer / colours / real level), then the any-build pattern checks of every game
rem address the tool uses (dump part skipped when the dumps are absent), then the DLL.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
for %%T in (combat_calc_test rush_speed_test rush_kicolor_test rush_reallevel_test decide_test) do (
  py -m ziglang cc -target x86_64-windows-gnu -mcx16 -fms-extensions -Xclang -fasync-exceptions -Wall tests/%%T.c -o build/%%T.exe
  if errorlevel 1 (echo ERROR: %%T did not build & exit /b 1)
  build\%%T.exe
  if errorlevel 1 (echo ERROR: %%T failed & exit /b 1)
)
py -I tests\rushki_patterns_test.py
if errorlevel 1 (echo ERROR: rushki_patterns_test failed & exit /b 1)
rem #31 guard of the Ki row style hook (KiStyleHook): bad / faulting charParam never reaches or crashes KiBarStyle
py -I tests\ki31_guard_test.py
if errorlevel 1 (echo ERROR: ki31_guard_test failed & exit /b 1)
py -I tests\rush_reallevel_patterns_test.py
if errorlevel 1 (echo ERROR: rush_reallevel_patterns_test failed & exit /b 1)
py -I tests\grva_known_test.py
if errorlevel 1 (echo ERROR: grva_known_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall combat.c -o build\Nioh3Combat.dll
if errorlevel 1 exit /b 1
echo built %~dp0build\Nioh3Combat.dll
exit /b 0
