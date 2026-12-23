@echo off
rem Nioh3Ktgl.dll - the Ktgl tool (service "ktgl", shared/abi/ktgl_abi.h). Offline build. No install.
call "%~dp0..\..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
where cl >nul 2>nul && goto :have
if exist "%~dp0..\..\..\tools\msvc\setup_x64.bat" call "%~dp0..\..\..\tools\msvc\setup_x64.bat"
:have
where cl >nul 2>nul || (echo ERROR: no MSVC toolchain found & exit /b 1)
if not exist build mkdir build
cl /nologo /TC /std:c11 /W4 /Fobuild\ /Febuild\ktgl_calc_test.exe tests\ktgl_calc_test.c || (echo ERROR: ktgl_calc_test did not build & exit /b 1)
build\ktgl_calc_test.exe || (echo ERROR: ktgl_calc_test failed & exit /b 1)
cl /nologo /TC /std:c11 /c /O2 /MT /GS /Gy /W4 /DNDEBUG /Fobuild\ ktgl.c || exit /b 1
link /nologo /DLL /OUT:build\Nioh3Ktgl.dll /PDB:build\Nioh3Ktgl.pdb /DEBUG:FULL /OPT:REF /OPT:ICF build\ktgl.obj kernel32.lib || exit /b 1
echo built %~dp0build\Nioh3Ktgl.dll
exit /b 0
