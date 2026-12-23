@echo off
rem Nioh3ExtraWeapons.dll (TASK #197465). Offline build. No install. Batch F: no Training (Core v4 tick, common/mod_tick.h).
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
rem what this mod's own manifest.ini has to say (that it parses is the core's test)
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
rem Page Provider kit (shared/page_kit.h) and the Weapon slots page ("page.ExtraWeapons", ew_pages.h)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -Wall -Wno-unused-function "%~dp0..\shared\tests\page_kit_test.c" -o "%~dp0build\page_kit_test.exe" || (echo ERROR: page_kit_test did not build & exit /b 1)
"%~dp0build\page_kit_test.exe" || (echo ERROR: page_kit_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -Wall -Wno-unused-function "%~dp0tests\ew_pages_test.c" -o "%~dp0build\ew_pages_test.exe" || (echo ERROR: ew_pages_test did not build & exit /b 1)
"%~dp0build\ew_pages_test.exe" || (echo ERROR: ew_pages_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O2 tests/extra_weapons_test.c -o build/extra_weapons_test.exe || (echo ERROR: extra_weapons_test did not build & exit /b 1)
build\extra_weapons_test.exe || (echo ERROR: extra_weapons_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall "%~dp0extraweapons.c" -o "%~dp0build\Nioh3ExtraWeapons.dll" -lgdi32 -lmsimg32 -lole32 || exit /b 1
echo built %~dp0build\Nioh3ExtraWeapons.dll
exit /b 0
