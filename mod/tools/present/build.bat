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
cl /nologo /TC /std:c11 /W4 /Fobuild\ /Febuild\present_v2_test.exe tests\present_v2_test.c
if errorlevel 1 (echo ERROR: present_v2_test did not build & exit /b 1)
build\present_v2_test.exe
if errorlevel 1 (echo ERROR: present_v2_test failed & exit /b 1)
rem v3: exactly-once submits, faulting / slow / busy clients, state; then a whole session, hooks included, against the recorded steps
cl /nologo /TC /std:c11 /O2 /W4 /Fobuild\ /Febuild\present_v3_test.exe tests\present_v3_test.c
if errorlevel 1 (echo ERROR: present_v3_test did not build & exit /b 1)
build\present_v3_test.exe
if errorlevel 1 (echo ERROR: present_v3_test failed & exit /b 1)
cl /nologo /TC /std:c11 /W4 /Fobuild\ /Febuild\present_sites_test.exe tests\present_sites_test.c
if errorlevel 1 (echo ERROR: present_sites_test did not build & exit /b 1)
build\present_sites_test.exe tests\osd_sequence.txt build\sites_sequence.txt
if errorlevel 1 (echo ERROR: present_sites_test failed & exit /b 1)
rem the hooks where that session does not go: arguments and results unchanged, one retry after a refused rewrite, faults, two threads
cl /nologo /TC /std:c11 /W4 /Fobuild\ /Febuild\present_hooks_test.exe tests\present_hooks_test.c
if errorlevel 1 (echo ERROR: present_hooks_test did not build & exit /b 1)
build\present_hooks_test.exe
if errorlevel 1 (echo ERROR: present_hooks_test failed & exit /b 1)
cl /nologo /TC /std:c11 /W4 /Fobuild\ /Febuild\vtdisk_test.exe tests\vtdisk_test.c
if errorlevel 1 (echo ERROR: vtdisk_test did not build & exit /b 1)
build\vtdisk_test.exe
if errorlevel 1 (echo ERROR: vtdisk_test failed & exit /b 1)
cl /nologo /TC /std:c11 /c /O2 /MT /GS /Gy /W4 /DNDEBUG /Fobuild\ present.c
if errorlevel 1 exit /b 1
link /nologo /DLL /OUT:build\Nioh3Present.dll /PDB:build\Nioh3Present.pdb /DEBUG:FULL /OPT:REF /OPT:ICF build\present.obj kernel32.lib
if errorlevel 1 exit /b 1
echo built %~dp0build\Nioh3Present.dll
exit /b 0
