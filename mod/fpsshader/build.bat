@echo off
rem Nioh3FpsShaders.dll (TASK #196308). Offline build. No install.
rem Shader-file swap, PSO shader swap, and VRS per-PSO capture. Command-list hooks stay in EngineFix.
rem VirtualProtect goes through the host table. A missing DLL leaves shaders stock.
setlocal
cd /d "%~dp0"
set QG_BUILD_NOWAIT=1
if exist "%~dp0..\..\tools\msvc\setup_x64.bat" (
    call "%~dp0..\..\tools\msvc\setup_x64.bat"
) else (
    call "tools\msvc\setup_x64.bat"
)
if errorlevel 1 exit /b 1
if not exist build mkdir build
set "CF=/nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
cl %CF% /Fobuild\ fpsshader.cpp
if errorlevel 1 exit /b 1
cl %CF% /Fobuild\ ..\perf\shaderfile.cpp ..\perf\vrs_capture.cpp ..\perf\skipfx_ini.cpp
if errorlevel 1 exit /b 1
cl %CF% /FI"%~dp0fs_force.h" /Fobuild\ ..\perf\psoswap.cpp
if errorlevel 1 exit /b 1
rc /nologo /fo build\shaderfile.res ..\perf\shaderfile.rc
if errorlevel 1 exit /b 1
link /nologo /DLL /OUT:build\Nioh3FpsShaders.dll /PDB:build\Nioh3FpsShaders.pdb /DEBUG:FULL /OPT:REF /OPT:ICF ^
    build\fpsshader.obj build\shaderfile.obj build\shaderfile.res build\psoswap.obj build\vrs_capture.obj build\skipfx_ini.obj ^
    kernel32.lib user32.lib advapi32.lib psapi.lib d3dcompiler.lib
if errorlevel 1 exit /b 1
echo built %~dp0build\Nioh3FpsShaders.dll
rem audit #2: the live particle levels come from Core ctx keys (shared/particle_ctx_keys.h)
cl /nologo /W4 /Febuild\particle_ctx_test.exe /Fobuild\ ..\shared\tests\particle_ctx_test.c
if errorlevel 1 exit /b 1
build\particle_ctx_test.exe
if errorlevel 1 exit /b 1
cl /nologo /W4 /Febuild\fs_ctx_test.exe /Fobuild\ ..\shared\tests\fs_ctx_test.c || exit /b 1
build\fs_ctx_test.exe || exit /b 1
exit /b 0
