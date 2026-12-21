@echo off
rem Nioh3Diagnostics.dll (TASK #196197). Offline build. No install.
rem Profiler bodies. Hooks stay in EngineFix. VirtualProtect goes through the host table.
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
cl %CF% /Fobuild\ diagnostics.cpp dg_stubs.cpp
if errorlevel 1 exit /b 1
cl %CF% /FI"%~dp0dg_force.h" /Fobuild\ ^
    ..\perf\jt.cpp ..\crash_guards\dxgidiag.cpp ..\overlay\hitchlog.cpp ..\overlay\memstats.cpp ^
    ..\perf\gpuprof.cpp ..\perf\sp.cpp ..\perf\fhlinger.cpp ..\loading\fnprobe.cpp ^
    ..\perf\livectl.cpp ..\perf\replayprof.cpp ..\overlay\perfsnap.cpp
if errorlevel 1 exit /b 1
rem jt.asm stays in EngineFix: those caves are the hook the patch table calls.
ml64 /nologo /c /W3 /Fobuild\replayprof_thunks.obj ..\perf\replayprof.asm
if errorlevel 1 exit /b 1
link /nologo /DLL /OUT:build\Nioh3Diagnostics.dll /PDB:build\Nioh3Diagnostics.pdb /DEBUG:FULL /OPT:REF /OPT:ICF ^
    build\diagnostics.obj build\dg_stubs.obj build\jt.obj build\dxgidiag.obj ^
    build\hitchlog.obj build\memstats.obj build\gpuprof.obj build\sp.obj build\fhlinger.obj ^
    build\fnprobe.obj build\livectl.obj build\replayprof.obj build\replayprof_thunks.obj build\perfsnap.obj ^
    kernel32.lib user32.lib psapi.lib dxgi.lib d3d12.lib advapi32.lib version.lib
if errorlevel 1 exit /b 1
echo built %~dp0build\Nioh3Diagnostics.dll
exit /b 0
