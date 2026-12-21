@echo off
rem Nioh3FramePacing.dll (TASK #196252). Offline build. No install.
rem CPU pacing, frame overlap, and the 120 fps AI timers. Present, wait, and timer patches stay in EngineFix.
rem VirtualProtect goes through the host table. The VRR online disarm and pmode.asm stay in EngineFix.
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
cl %CF% /Fobuild\ framepacing.cpp
if errorlevel 1 exit /b 1
cl %CF% /FI"%~dp0fp_force.h" /Fobuild\ ^
    ..\perf\frameoverlap.cpp ..\perf\pmode.cpp ..\perf\timerres.cpp ^
    ..\perf\thrsched.cpp ..\perf\thrsched_rtp.cpp ..\perf\thrsched_flp.cpp ..\perf\thrsched_fpw.cpp ^
    ..\perf\rnt.cpp ^
    ..\fps120\aitimer120.cpp ..\fps120\fullrate120.cpp ..\fps120\groupthink120.cpp
if errorlevel 1 exit /b 1
link /nologo /DLL /OUT:build\Nioh3FramePacing.dll /PDB:build\Nioh3FramePacing.pdb /DEBUG:FULL /OPT:REF /OPT:ICF ^
    build\framepacing.obj build\frameoverlap.obj build\pmode.obj build\timerres.obj ^
    build\thrsched.obj build\thrsched_rtp.obj build\thrsched_flp.obj build\thrsched_fpw.obj build\rnt.obj ^
    build\aitimer120.obj build\fullrate120.obj build\groupthink120.obj ^
    kernel32.lib user32.lib d3d12.lib dxgi.lib advapi32.lib winmm.lib version.lib psapi.lib
if errorlevel 1 exit /b 1
echo built %~dp0build\Nioh3FramePacing.dll
rem The host table must be a copy. EngineFix's FpHost is a stack local (TASK #196793).
cl %CF% /Fobuild\ tests\host_lifetime.cpp
if errorlevel 1 exit /b 1
link /nologo /OUT:build\host_lifetime.exe build\host_lifetime.obj ^
    build\frameoverlap.obj build\pmode.obj build\timerres.obj ^
    build\thrsched.obj build\thrsched_rtp.obj build\thrsched_flp.obj build\thrsched_fpw.obj build\rnt.obj ^
    build\aitimer120.obj build\fullrate120.obj build\groupthink120.obj ^
    kernel32.lib user32.lib d3d12.lib dxgi.lib advapi32.lib winmm.lib version.lib psapi.lib
if errorlevel 1 exit /b 1
build\host_lifetime.exe
if errorlevel 1 exit /b 1
exit /b 0
