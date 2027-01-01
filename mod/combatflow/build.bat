@echo off
rem Nioh3CombatFlow.dll - Combat Flow (Cancel, Guardian Spirit, Extra Weapons). Offline build. No install.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
rem the rows against the code and the shipped ini
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
rem the rules without the game: Guardian Spirit, Cancel, the page, the settings of the two old mods, Extra Weapons
set CT=-target x86_64-windows-gnu -mcx16 -std=c11 -O1 -UNDEBUG -Wall -Wno-unused-function
for %%t in (gs_calc_test cn_calc_test cf_pages_test) do (
  py -m ziglang cc %CT% tests/%%t.c -o build/%%t.exe || (echo ERROR: %%t did not build & exit /b 1)
  build\%%t.exe || (echo ERROR: %%t failed & exit /b 1)
)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -Wall -Wno-unused-function "%~dp0..\shared\tests\page_kit_test.c" -o build\page_kit_test.exe || (echo ERROR: page_kit_test did not build & exit /b 1)
build\page_kit_test.exe || (echo ERROR: page_kit_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O2 tests/extra_weapons_test.c -o build/extra_weapons_test.exe || (echo ERROR: extra_weapons_test did not build & exit /b 1)
build\extra_weapons_test.exe || (echo ERROR: extra_weapons_test failed & exit /b 1)
rem switched off at any moment: weapons 1 and 2 each back in their own slot (the mod's own tick on a made-up inventory)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -fms-extensions -Xclang -fasync-exceptions -O2 -Wall -Wno-unused-function tests/ew_restore_test.c -o build/ew_restore_test.exe || (echo ERROR: ew_restore_test did not build & exit /b 1)
build\ew_restore_test.exe || (echo ERROR: ew_restore_test failed & exit /b 1)
rem the third diamond in the game's weapon display, on a made-up one
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -fms-extensions -Xclang -fasync-exceptions -O2 -Wall -Wno-unused-function tests/wd_test.c -o build/wd_test.exe || (echo ERROR: wd_test did not build & exit /b 1)
build\wd_test.exe || (echo ERROR: wd_test failed & exit /b 1)
rem the game's real action table (when the game is on this PC), Cancel's places on the game dumps
py -I tests\gs_archive_test.py || (echo ERROR: gs_archive_test failed & exit /b 1)
py -I tests\cn_patterns_test.py || (echo ERROR: cn_patterns_test failed & exit /b 1)
rem where the actions Cancel lets through lead to, in the move tables of every weapon (when the game is on this PC)
py -I tests\cn_moves_test.py || (echo ERROR: cn_moves_test failed & exit /b 1)
py -I tests\wd_patterns_test.py || (echo ERROR: wd_patterns_test failed & exit /b 1)
rem CN_EXTRA: for a test build only, -DCN_MIST_LOG logs what each Mist press met
set CF=-target x86_64-windows-gnu -mcx16 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function %CN_EXTRA%
rem the whole mod on the game's own key scan from the dumps: every switch, player and enemy, off, paused, the other Cancel mod
py -m ziglang cc %CF% -O1 -UNDEBUG tests/cn_dump_test.c -o build/cn_dump_test.exe -lgdi32 -lmsimg32 -lole32 || (echo ERROR: cn_dump_test did not build & exit /b 1)
py -I "%~dp0tests\cn_dump_test.py" build\cn_dump_test.exe || (echo ERROR: cn_dump_test failed & exit /b 1)
py -m ziglang cc %CF% -shared -O2 -fvisibility=hidden combatflow.c -o build\Nioh3CombatFlow.dll -lgdi32 -lmsimg32 -lole32 || exit /b 1
echo built %~dp0build\Nioh3CombatFlow.dll
exit /b 0
