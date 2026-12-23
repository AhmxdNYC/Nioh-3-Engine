@echo off
rem Nioh3Probe.dll - the Probe tool (service "probe", shared/abi/probe_abi.h). Offline build. No install.
call "%~dp0..\..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
where cl >nul 2>nul && goto :have
if exist "%~dp0..\..\..\tools\msvc\setup_x64.bat" call "%~dp0..\..\..\tools\msvc\setup_x64.bat"
:have
where cl >nul 2>nul || (echo ERROR: no MSVC toolchain found & exit /b 1)
if not exist build mkdir build
cl /nologo /TC /std:c11 /W4 /Fobuild\ /Febuild\probe_calc_test.exe tests\probe_calc_test.c || (echo ERROR: probe_calc_test did not build & exit /b 1)
build\probe_calc_test.exe || (echo ERROR: probe_calc_test failed & exit /b 1)
cl /nologo /TC /std:c11 /c /O2 /MT /GS /Gy /W4 /DNDEBUG /Fobuild\ probe.c || exit /b 1
link /nologo /DLL /OUT:build\Nioh3Probe.dll /PDB:build\Nioh3Probe.pdb /DEBUG:FULL /OPT:REF /OPT:ICF build\probe.obj kernel32.lib || exit /b 1
echo built %~dp0build\Nioh3Probe.dll
exit /b 0
