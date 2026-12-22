@echo off
rem Nioh3ColorFilters.dll (TASK #196173; audit crossmod #1 / #7). Offline build. No install.
rem Owns the color filter: [Look] settings (own ini), page.ColorFilters, the "colorfilters" service, the grade math and the
rem drawer (cf_look.cpp: composite twins through the Pso tool's "pso" service).
setlocal
cd /d "%~dp0"
set QG_BUILD_NOWAIT=1
where cl >nul 2>nul && goto :have
if exist "%~dp0..\..\tools\msvc\setup_x64.bat" (
    call "%~dp0..\..\tools\msvc\setup_x64.bat"
) else (
    call "tools\msvc\setup_x64.bat"
)
:have
where cl >nul 2>nul || (echo ERROR: no MSVC toolchain found & exit /b 1)
if not exist build mkdir build
rem the grade math (presets, sliders, macros) and the page's row rules
cl /nologo /Od /EHsc /std:c++17 /W4 /Febuild\colorgrade_test.exe /Fobuild\colorgrade_test.obj tests\colorgrade_test.cpp
if errorlevel 1 exit /b 1
build\colorgrade_test.exe >build\colorgrade_test.txt || (type build\colorgrade_test.txt & exit /b 1)
cl /nologo /Od /EHsc /std:c++17 /W4 /Febuild\cf_settings_test.exe /Fobuild\cf_settings_test.obj tests\cf_settings_test.cpp
if errorlevel 1 exit /b 1
build\cf_settings_test.exe
if errorlevel 1 exit /b 1
rem the drawer's rules: arming, the patched grade, twin reuse, the stream walk
cl /nologo /Od /EHsc /std:c++17 /W4 /Febuild\cf_look_test.exe /Fobuild\cf_look_test.obj tests\cf_look_test.cpp
if errorlevel 1 exit /b 1
build\cf_look_test.exe
if errorlevel 1 exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /WX /permissive- /DNDEBUG /Fobuild\ colorfilters.cpp cf_look.cpp
if errorlevel 1 exit /b 1
link /nologo /DLL /OUT:build\Nioh3ColorFilters.dll /PDB:build\Nioh3ColorFilters.pdb /DEBUG:FULL /OPT:REF /OPT:ICF build\colorfilters.obj build\cf_look.obj kernel32.lib user32.lib
if errorlevel 1 exit /b 1
echo built %~dp0build\Nioh3ColorFilters.dll
exit /b 0
