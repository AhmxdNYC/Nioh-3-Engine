@echo off
rem Nioh3Pso.dll - the Pso tool (service "pso", shared/abi/pso_abi.h; audit crossmod #1 / #3). Offline build. No install.
rem Checks: the pure parts (pso_calc.h, common/pso_key_calc.h), then the DLL on a real D3D12 device of this PC (WARP when there
rem is no GPU): rewriter, observers, library loads, tracking, twins bound through SetPipelineState / Reset (tests/pso_harness.cpp).
setlocal
cd /d "%~dp0"
set QG_BUILD_NOWAIT=1
where cl >nul 2>nul && goto :have
if exist "%~dp0..\..\..\tools\msvc\setup_x64.bat" (
    call "%~dp0..\..\..\tools\msvc\setup_x64.bat"
) else (
    call "tools\msvc\setup_x64.bat"
)
:have
where cl >nul 2>nul || (echo ERROR: no MSVC toolchain found & exit /b 1)
if not exist build mkdir build
cl /nologo /Od /EHsc /std:c++17 /W4 /WX /Febuild\pso_calc_test.exe /Fobuild\pso_calc_test.obj tests\pso_calc_test.cpp
if errorlevel 1 exit /b 1
build\pso_calc_test.exe
if errorlevel 1 exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /WX /permissive- /DNDEBUG /Fobuild\ pso.cpp
if errorlevel 1 exit /b 1
link /nologo /DLL /OUT:build\Nioh3Pso.dll /PDB:build\Nioh3Pso.pdb /DEBUG:FULL /OPT:REF /OPT:ICF build\pso.obj kernel32.lib user32.lib
if errorlevel 1 exit /b 1
echo built %~dp0build\Nioh3Pso.dll
cl /nologo /Od /EHsc /std:c++17 /W4 /Febuild\pso_harness.exe /Fobuild\pso_harness.obj tests\pso_harness.cpp /link d3d12.lib d3dcompiler.lib kernel32.lib
if errorlevel 1 exit /b 1
build\pso_harness.exe "%~dp0build\Nioh3Pso.dll"
if errorlevel 1 exit /b 1
for %%m in (proxy late early) do build\pso_harness.exe "%~dp0build\Nioh3Pso.dll" %%m || exit /b 1
exit /b 0
