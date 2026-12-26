@echo off
rem Nioh3Outfits.dll - Outfits (a mod of its own since 2.0.28). Offline build and tests, no game. No install.
rem Compiles only mod/outfits + shared infra (shared/, common/engine_paths, n3engine core_api.h).
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
set QG_BUILD_NOWAIT=1
if exist "%~dp0..\..\tools\msvc\setup_x64.bat" (
    call "%~dp0..\..\tools\msvc\setup_x64.bat"
) else if exist "tools\msvc\setup_x64.bat" (
    call "tools\msvc\setup_x64.bat"
)
where cl >nul 2>nul || (echo cl not found: run the MSVC setup first & exit /b 1)
if not exist build mkdir build
if not exist build\t mkdir build\t
where py >nul 2>nul && py -I tools\gen_rvas.py --check || exit /b 1
set "CF=/nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /WX /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
rem what this mod's own manifest.ini has to say (that it parses is the core's test)
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
cl %CF% /Fobuild\ outfits.cpp of_gamerva.cpp || exit /b 1
link /nologo /DLL /OUT:build\Nioh3Outfits.dll /PDB:build\Nioh3Outfits.pdb /DEBUG:FULL /OPT:REF /OPT:ICF ^
    build\outfits.obj build\of_gamerva.obj kernel32.lib user32.lib advapi32.lib || exit /b 1
echo built %~dp0build\Nioh3Outfits.dll

rem ---- offline tests ----
set "TF=/nologo /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /Fobuild\t\"
rem every byte pattern is unique on the 3.00.02 / 3.00.01 / 2.02 dumps and decodes to the hand-found sites (skips without the dumps)
where py >nul 2>nul && py -I tests\test_outfit_patterns.py || exit /b 1
rem list, wear / switch / original look, record, gate, body plan, masks, mask site
cl %TF% /Febuild\outfits_test.exe tests\outfits_test.cpp || exit /b 1
build\outfits_test.exe || exit /b 1
cl %TF% /Febuild\outfitbody_test.exe tests\outfitbody_test.cpp || exit /b 1
build\outfitbody_test.exe || exit /b 1
rem the body page's files in both folder layouts
cl %TF% /Febuild\outfitbody_layout_test.exe tests\outfitbody_layout_test.cpp || exit /b 1
build\outfitbody_layout_test.exe || exit /b 1
rem every piece of the 7 recorded outfits on the real game tables + fuzz (skips without the game; reads the game files only)
cl %TF% /O2 /Febuild\outfits_tables_test.exe tests\outfits_tables_test.cpp || exit /b 1
where py >nul 2>nul && py -I tests\test_outfit_tables.py || exit /b 1
rem show on any armor: the bytes decode, a piece needs a look for the sex, who wins a slot, which words change
cl %TF% /WX /Febuild\outfitany_test.exe tests\outfitany_test.cpp || exit /b 1
build\outfitany_test.exe || exit /b 1
rem the one address lookup: every part fails closed on its own
cl %TF% /WX /Febuild\of_addr_test.exe tests\of_addr_test.cpp of_gamerva.cpp || exit /b 1
build\of_addr_test.exe || exit /b 1
rem the menu / control half of the safety gate
cl %TF% /WX /Febuild\of_gate_test.exe tests\of_gate_test.cpp || exit /b 1
build\of_gate_test.exe || exit /b 1
rem both pages, row by row, against the recording; then through the pages service
cl %TF% /WX /Febuild\rows_golden_test.exe tests\rows_golden_test.cpp || exit /b 1
build\rows_golden_test.exe tests\fixtures || exit /b 1
cl %TF% /WX /Febuild\of_pages_test.exe tests\of_pages_test.cpp || exit /b 1
build\of_pages_test.exe || exit /b 1
rem the built DLL with a fake Core, a fake GameState tool and fake game memory: picks, every refusal, missing partners, off / on
cl %TF% /WX /Febuild\of_dll_test.exe tests\of_dll_test.cpp || exit /b 1
build\of_dll_test.exe build\Nioh3Outfits.dll || exit /b 1
exit /b 0
