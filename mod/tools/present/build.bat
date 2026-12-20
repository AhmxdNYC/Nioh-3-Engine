@echo off
rem Nioh3Present.dll - the Present tool (service "present", shared/abi/present_abi.h). Offline build. No install.
setlocal
cd /d "%~dp0"
where cl >nul 2>nul && goto :have
if exist "%~dp0..\..\..\tools\msvc\setup_x64.bat" call "%~dp0..\..\..\tools\msvc\setup_x64.bat"
:have
where cl >nul 2>nul || (echo ERROR: no MSVC toolchain found & exit /b 1)
if not exist build mkdir build
cl /nologo /TC /std:c11 /W4 /Fobuild\ /Febuild\present_calc_test.exe tests\present_calc_test.c
if errorlevel 1 (echo ERROR: present_calc_test did not build & exit /b 1)
build\present_calc_test.exe
if errorlevel 1 (echo ERROR: present_calc_test failed & exit /b 1)
cl /nologo /TC /std:c11 /c /O2 /MT /GS /Gy /W4 /DNDEBUG /Fobuild\ present.c
if errorlevel 1 exit /b 1
link /nologo /DLL /OUT:build\Nioh3Present.dll /PDB:build\Nioh3Present.pdb /DEBUG:FULL /OPT:REF /OPT:ICF build\present.obj kernel32.lib
if errorlevel 1 exit /b 1
echo built %~dp0build\Nioh3Present.dll
exit /b 0
