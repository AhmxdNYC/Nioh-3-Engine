@echo off
rem Nioh3Menu.dll - the Menu tool: the mod menu and everything mods draw over the game (services "menustate" and "overlay",
rem shared/abi/). Offline build. No install. The menu's screen tests are the python ones in mod\Nioh3EngineFix\tests (tests\menu_src.ini).
call "%~dp0..\..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
where cl >nul 2>nul && goto :have
if exist "%~dp0..\..\..\tools\msvc\setup_x64.bat" call "%~dp0..\..\..\tools\msvc\setup_x64.bat"
:have
where cl >nul 2>nul || (echo ERROR: no MSVC toolchain found & exit /b 1)
where py >nul 2>nul || (echo py not found & exit /b 1)
if not exist build\t mkdir build\t
rem what this mod's own manifest.ini has to say (that it parses is the core's test)
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
py -I tools\gen_rvas.py --check || exit /b 1
rem every overlay of every mod hides by the menu's one rule
py -I tests\run_overlay_rule.py || exit /b 1
rem no name of a mod, heading or page in the menu's code
py -I tests\test_no_mod_names.py || exit /b 1
rem no page of any mod has a "Mod menu" or "Close" row
py -I tests\run_no_close_row.py || exit /b 1
py -I ..\..\..\tools\anybuild_patterns.py --name Menu --rvas mod/tools/menu/rvas.json || exit /b 1

set "CF=/nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
cl %CF% /W4 /WX /Fobuild\ menu_main.cpp menu_gamerva.cpp || exit /b 1
cl %CF% /W4 /MP /Fobuild\ menu.cpp menu_start.cpp menu_overlay.cpp updatecheck.cpp updatecheck_https.cpp steam_text.cpp sonypad.cpp inputlog.cpp ^
    ..\..\overlay\osd.cpp ..\..\common\reports_client.cpp || exit /b 1
rem version resource: CompanyName marks our mods for the crash report
rc /nologo /fo build\menu.res menu.rc || exit /b 1
link /nologo /DLL /RELEASE /OUT:build\Nioh3Menu.dll /PDB:build\Nioh3Menu.pdb /DEBUG:FULL /OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT /MACHINE:X64 ^
    build\menu_main.obj build\menu_gamerva.obj build\menu.obj build\menu_start.obj build\menu_overlay.obj build\updatecheck.obj ^
    build\updatecheck_https.obj build\steam_text.obj build\sonypad.obj build\inputlog.obj build\osd.obj build\reports_client.obj build\menu.res ^
    kernel32.lib user32.lib gdi32.lib shell32.lib winhttp.lib version.lib || exit /b 1
echo built %~dp0build\Nioh3Menu.dll

rem ---- offline tests (no game) ----
set "TF=/nologo /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /I. /Fobuild\t\"
for %%t in (page_data sections overlay_rule mask_lease menu_action_slot menu_remote_svc game_note help_wrap overlayprompt inputhist_cache rushhud titlegate codes hud_layout reset card_filter) do (
    cl %TF% /Febuild\%%t_test.exe tests\%%t_test.cpp || exit /b 1
    build\%%t_test.exe || exit /b 1
)
rem the HUD lookup uses the same scanner as the game; NIOH3_HUD_DUMP = a decrypted image to check too
cl %TF% /Febuild\hud_patterns_test.exe tests\hud_patterns_test.cpp || exit /b 1
if defined NIOH3_HUD_DUMP (build\hud_patterns_test.exe "%NIOH3_HUD_DUMP%" || exit /b 1) else (build\hud_patterns_test.exe || exit /b 1)
rem the DLL alone, with a service name taken, with a Core that has no services, and started with every switch on / the menu and the pad off
cl %TF% /WX /Febuild\menu_dll_test.exe tests\menu_dll_test.cpp xinput.lib || exit /b 1
rem hooks: with stand-ins for the Present and the Reports tool; fake_core.cpp is the Core.dll the DLL asks
if not exist build\t\core mkdir build\t\core
cl %TF% /WX /LD /Febuild\t\core\Core.dll tests\fake_core.cpp || exit /b 1
for %%m in (alone refused refused2 oldcore start off hooks) do build\menu_dll_test.exe build\Nioh3Menu.dll %%m || exit /b 1
exit /b 0
