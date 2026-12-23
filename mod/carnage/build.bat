@echo off
rem Carnage Select (Nioh3Carnage.dll, 2.0.28): its own mod, own [Mods] Carnage switch, own tab (page.Carnage).
rem Steps: the pure Carnage rules (tests below), then the DLL. Needs MSVC (cl, link) + Windows SDK: PATH, ..\..\tools\msvc, vswhere.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
rem #162114 quiet gate: wait while a live fps measurement holds a measuring lock (uo quiet.py wait-lock; exit 11 after
rem QG_LOCK_WAIT_MIN, default 120). QG_BUILD_NOWAIT=1 skips it (CI); no uo checkout or no py = no wait.
if not defined UO_ROOT set "UO_ROOT=%USERPROFILE%\universal-optimizer"
if "%QG_BUILD_NOWAIT%"=="1" goto :qgdone
if not exist "%UO_ROOT%\tools\harness\quiet.py" goto :qgdone
where py >nul 2>nul || goto :qgdone
py -I "%UO_ROOT%\tools\harness\quiet.py" wait-lock
if not "%ERRORLEVEL%"=="0" (echo ERROR: an fps measurement still holds the measuring lock, or the lock check itself failed - build not started & exit /b %ERRORLEVEL%)
:qgdone
where cl >nul 2>nul && goto :have
if exist "%~dp0..\..\tools\msvc\setup_x64.bat" ( call "%~dp0..\..\tools\msvc\setup_x64.bat" & goto :have )
if exist "tools\msvc\setup_x64.bat" ( call "tools\msvc\setup_x64.bat" & goto :have )
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
        call "%%i\VC\Auxiliary\Build\vcvars64.bat" >nul
    )
)
:have
where cl >nul 2>nul || (echo ERROR: no MSVC toolchain found & exit /b 1)
if not exist build mkdir build
if not exist bin mkdir bin
rem what this mod's own manifest.ini has to say (that it parses is the core's test)
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
rem Carnage rules: DLC refusal (fail-closed), row steps, packed pick, request block, queue slot, seed mix, Depths layout search
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\carnage_calc_test.obj /Febuild\carnage_calc_test.exe tests\carnage_calc_test.cpp >build\carnage_calc_test.txt 2>&1 || (type build\carnage_calc_test.txt & exit /b 1)
build\carnage_calc_test.exe || exit /b 1
rem Depths all floor bosses: the pool, the pick, the struct, the callers, when it may act (pure); then the hook on fake game code
cl /nologo /EHsc /std:c++17 /W4 /I.. /Fobuild\depths_calc_test.obj /Febuild\depths_calc_test.exe tests\depths_calc_test.cpp >build\depths_calc_test.txt 2>&1 || (type build\depths_calc_test.txt & exit /b 1)
build\depths_calc_test.exe || exit /b 1
py -m ziglang c++ -target x86_64-windows-gnu -O1 -fms-extensions -fno-exceptions -Xclang -fasync-exceptions -std=c++17 -Wall -Wno-unused-function tests\depths_hook_test.cpp -o build\depths_hook_test.exe >build\depths_hook_test.txt 2>&1 || (type build\depths_hook_test.txt & exit /b 1)
build\depths_hook_test.exe || exit /b 1
rem The byte patterns against the game dumps (DLC2 builds: one match each; pre-DLC2: no Carnage code). Skipped without dumps.
set DUMPS=%~1
if "%DUMPS%"=="" set DUMPS=D:\nioh3-re
py -I tests\carnage_patterns_test.py "%DUMPS%" || exit /b 1
rem The DLL (zig c++, as soulcores / jumpscare). Static C++ runtime pieces only: the game folder ships no libstdc++ / libgcc.
rem -fno-exceptions: no C++ try / catch here; clang windows-gnu C++ cleanups crash the compiler with -fasync-exceptions (kept for the SEH reads).
py -m ziglang c++ -target x86_64-windows-gnu -shared -O2 -fms-extensions -fno-exceptions -Xclang -fasync-exceptions -std=c++17 -Wall -Wno-unused-function -fvisibility=hidden carnage.cpp -o build\Nioh3Carnage.dll >build\dll.txt 2>&1 || (type build\dll.txt & exit /b 1)
echo built %~dp0build\Nioh3Carnage.dll
endlocal
