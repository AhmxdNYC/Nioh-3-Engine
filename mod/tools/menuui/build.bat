@echo off
rem Nioh3MenuUi.dll - the MenuUi tool (service "menuui", shared/abi/menuui_abi.h). Offline build. No install.
rem Pictures of sample pages, no game: build\menuui_render.exe build\Nioh3MenuUi.dll <folder>
call "%~dp0..\..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
where cl >nul 2>nul && goto :have
if exist "%~dp0..\..\..\tools\msvc\setup_x64.bat" call "%~dp0..\..\..\tools\msvc\setup_x64.bat"
:have
where cl >nul 2>nul || (echo ERROR: no MSVC toolchain found & exit /b 1)
if not exist build mkdir build
rc /nologo /fo build\menuui.res menuui.rc || exit /b 1
cl /nologo /TC /std:c11 /c /O2 /MT /GS /Gy /W4 /DNDEBUG /Fobuild\ menuui.c mu_layout.c mu_draw.c mu_text.c || exit /b 1
cl /nologo /TC /std:c11 /O2 /MT /W4 /Fobuild\ /Febuild\mu_calc_test.exe tests\mu_calc_test.c || (echo ERROR: mu_calc_test did not build & exit /b 1)
build\mu_calc_test.exe || (echo ERROR: mu_calc_test failed & exit /b 1)
cl /nologo /std:c11 /O2 /MT /W4 /Fobuild\ /Febuild\mu_paint_test.exe tests\mu_paint_test.c /link build\mu_layout.obj build\mu_draw.obj build\mu_text.obj build\menuui.res || (echo ERROR: mu_paint_test did not build & exit /b 1)
build\mu_paint_test.exe || (echo ERROR: mu_paint_test failed & exit /b 1)
link /nologo /DLL /OUT:build\Nioh3MenuUi.dll /PDB:build\Nioh3MenuUi.pdb /DEBUG:FULL /OPT:REF /OPT:ICF build\menuui.obj build\mu_layout.obj build\mu_draw.obj build\mu_text.obj build\menuui.res kernel32.lib || exit /b 1
cl /nologo /TC /std:c11 /O2 /MT /W4 /Fobuild\ /Febuild\menuui_render.exe tests\menuui_render.c || (echo ERROR: menuui_render did not build & exit /b 1)
build\menuui_render.exe build\Nioh3MenuUi.dll || (echo ERROR: menuui_render failed & exit /b 1)
echo built %~dp0build\Nioh3MenuUi.dll
exit /b 0
