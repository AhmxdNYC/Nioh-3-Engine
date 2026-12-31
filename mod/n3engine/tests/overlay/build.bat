@echo off
rem overlaytest: the file overlay with a real ASI loader and a stand-in game. Needs ..\..\bin (n3engine build.bat) and the loader DLL.
rem   build.bat <ual10 dinput8.dll> [out folder]      then run overlaytest.exe in the out folder
setlocal
cd /d "%~dp0"
if "%~1"=="" ( echo usage: build.bat dinput8.dll [out] & exit /b 2 )
set OUT=%~2
if "%OUT%"=="" set OUT=..\..\build\overlaytest
where cl >nul 2>nul && goto :have
if exist "..\..\..\..\tools\msvc\setup_x64.bat" ( call "..\..\..\..\tools\msvc\setup_x64.bat" & goto :have )
echo ERROR: no MSVC toolchain found
exit /b 1
:have
if not exist "%OUT%\obj" mkdir "%OUT%\obj"
set CF=/nologo /O2 /MT /EHsc /W4 /WX /std:c++17 /D_SILENCE_CXX20_U8PATH_DEPRECATION_WARNING /Fo"%OUT%\obj\\"
cl %CF% /Fe"%OUT%\standin.exe" standin.cpp /link dinput8.lib dxguid.lib user32.lib || exit /b 1
cl %CF% /Fe"%OUT%\overlaytest.exe" overlaytest.cpp /link user32.lib || exit /b 1
cl %CF% /LD /Fe"%OUT%\otherloader.dll" otherloader.cpp || exit /b 1
cl %CF% /LD /Fe"%OUT%\refuse.dll" refuse.cpp || exit /b 1
cl %CF% /LD /DMISSING /Fe"%OUT%\obj\missing.dll" /Fo"%OUT%\obj\m.obj" refuse.cpp || exit /b 1
cl %CF% /LD /DNEEDS /Fe"%OUT%\needs_missing.dll" /Fo"%OUT%\obj\n.obj" refuse.cpp /link "%OUT%\obj\missing.lib" || exit /b 1
copy /y ..\..\bin\Nioh3Engine.asi "%OUT%\" >nul || exit /b 1
copy /y ..\..\bin\Common\Core.dll "%OUT%\" >nul || exit /b 1
copy /y ..\..\build\stub_mod.dll "%OUT%\" >nul || exit /b 1
copy /y ..\..\build\stub_gate.dll "%OUT%\" >nul || exit /b 1
copy /y "%~1" "%OUT%\ual10.dll" >nul || exit /b 1
del /q "%OUT%\*.lib" "%OUT%\*.exp" 2>nul
exit /b 0
