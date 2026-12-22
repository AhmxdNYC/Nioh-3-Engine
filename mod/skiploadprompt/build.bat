@echo off
rem Nioh3SkipLoadPrompt.dll - Skip Load Prompt (a mod of its own). Offline build. No install. It hooks nothing itself.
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
rem its ini, its row in every state, and the whole mod with a stand-in Trips tool: present, older, missing, late
cl /nologo /EHsc /std:c++17 /W4 /WX /DUNICODE /D_UNICODE /Fobuild\slp_test.obj /Febuild\slp_test.exe tests\slp_test.cpp || exit /b 1
build\slp_test.exe || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ skiploadprompt.cpp || exit /b 1
link /nologo /DLL /OUT:build\Nioh3SkipLoadPrompt.dll /PDB:build\Nioh3SkipLoadPrompt.pdb /DEBUG:FULL /OPT:REF /OPT:ICF build\skiploadprompt.obj kernel32.lib || exit /b 1
echo built %~dp0build\Nioh3SkipLoadPrompt.dll
exit /b 0
