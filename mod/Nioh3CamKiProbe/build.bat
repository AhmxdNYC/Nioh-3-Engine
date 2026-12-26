@echo off
rem Read-only probe ASI. Needs MSVC (cl, link). Calls the portable toolchain if cl is not on PATH.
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
echo ERROR: no MSVC toolchain found
exit /b 1
:have
where cl >nul 2>nul || (echo ERROR: no MSVC toolchain found & exit /b 1)
if not exist build mkdir build
if not exist bin mkdir bin
rem what this mod's own manifest.ini has to say (that it parses is the core's test)
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
cl /nologo /c /O2 /MT /EHa /GS /W4 /permissive- /std:c++17 /D_CRT_SECURE_NO_WARNINGS /DNDEBUG /Fobuild\ ..\camki\main.cpp ..\camki\rt.cpp ..\camki\game.cpp ..\camki\hook.cpp ..\camki\screen.cpp ..\camki\camera.cpp ..\camki\diag.cpp ..\camki\gamerva.cpp ..\camki\cam_post.cpp ..\camki\cam_pages.cpp || exit /b 1
if not exist bin\Mods\CamKi mkdir bin\Mods\CamKi
link /nologo /DLL /OUT:bin\Mods\CamKi\Nioh3CamKiProbe.dll /PDB:build\Nioh3CamKiProbe.pdb /DEBUG:FULL /OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT /MACHINE:X64 build\main.obj build\rt.obj build\game.obj build\hook.obj build\screen.obj build\camera.obj build\diag.obj build\gamerva.obj build\cam_post.obj build\cam_pages.obj kernel32.lib user32.lib || exit /b 1
rem Release fallback until the installer step: the same binary, still named for the root .asi slot.
copy /y bin\Mods\CamKi\Nioh3CamKiProbe.dll bin\Nioh3CamKiProbe.asi >nul || exit /b 1
cl /nologo /O2 /MT /EHa /W4 /permissive- /std:c++17 /D_CRT_SECURE_NO_WARNINGS /Fobuild\ /Febuild\probe_test.exe tests\probe_test.cpp || exit /b 1
build\probe_test.exe || exit /b 1
rem 2.0.28: the Camera Customization page (page.CamKi) and Camera effects off (was EngineFix XPOST): pure parts
cl /nologo /O2 /MT /EHsc /W4 /WX /permissive- /std:c++17 /D_CRT_SECURE_NO_WARNINGS /Fobuild\ /Febuild\cam_pages_calc_test.exe tests\cam_pages_calc_test.cpp || exit /b 1
build\cam_pages_calc_test.exe || exit /b 1
rem LockOnPull: the numbers, and the hook code with the registers the game has there
cl /nologo /O2 /MT /EHa /W4 /WX /permissive- /std:c++17 /D_CRT_SECURE_NO_WARNINGS /Fobuild\ /Febuild\lock_pull_test.exe tests\lock_pull_test.cpp ..\camki\hook.cpp ..\camki\rt.cpp kernel32.lib || exit /b 1
build\lock_pull_test.exe || exit /b 1
rem the soul-core follow with Soul Cores missing, loading later, and present (cam_soul.h)
cl /nologo /O2 /MT /EHsc /W4 /permissive- /std:c++17 /D_CRT_SECURE_NO_WARNINGS /Fobuild\ /Febuild\cam_soul_test.exe tests\cam_soul_test.cpp || exit /b 1
build\cam_soul_test.exe || exit /b 1
cl /nologo /O2 /MT /EHa /W4 /permissive- /std:c++17 /D_CRT_SECURE_NO_WARNINGS /Fobuild\ /Febuild\hook_equiv_test.exe tests\hook_equiv_test.cpp ..\camki\hook.cpp ..\camki\rt.cpp kernel32.lib || exit /b 1
build\hook_equiv_test.exe || exit /b 1
rem #anybuild: every rvas.json pattern unique on 3.00.01 + 3.00.02, wildcards only on displacements / branch targets (skips without the dumps)
where py >nul 2>nul && (py -I "%~dp0tools\gen_rvas.py" --check || exit /b 1)
where py >nul 2>nul && (py -I "%~dp0..\..\tools\anybuild_patterns.py" --name CamKiProbe --rvas mod/Nioh3CamKiProbe/rvas.json || exit /b 1)
echo built %~dp0bin\Mods\CamKi\Nioh3CamKiProbe.dll
endlocal
