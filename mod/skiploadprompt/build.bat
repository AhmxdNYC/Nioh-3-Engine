@echo off
rem Nioh3SkipLoadPrompt.dll - less waiting at the game's screens (a mod of its own). Offline build. No install.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
set QG_BUILD_NOWAIT=1
if exist "%~dp0..\..\tools\msvc\setup_x64.bat" (
    call "%~dp0..\..\tools\msvc\setup_x64.bat" || exit /b 1
) else (
    call "tools\msvc\setup_x64.bat" || exit /b 1
)
if not exist build\test mkdir build\test
py -I "%~dp0tools\gen_rvas.py" --check || exit /b 1
rem what this mod's own manifest.ini has to say (that it parses is the core's test)
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
rem SkipStartLogos: the bytes it checks, the emptied list, the code at the place it changes run for real
cl /nologo /EHsc /std:c++17 /W4 /WX /DUNICODE /D_UNICODE /Fobuild\startskip_test.obj /Febuild\startskip_test.exe tests\startskip_test.cpp || exit /b 1
build\startskip_test.exe || exit /b 1
ml64 /nologo /c /W3 /Fobuild\shortdeath_asm.obj shortdeath.asm || exit /b 1
rem its ini, its rows in every state, and the whole mod with a stand-in Trips tool: present, older, missing, late
cl /nologo /EHsc /std:c++17 /W4 /WX /DUNICODE /D_UNICODE /Fobuild\test\ /Febuild\slp_test.exe tests\slp_test.cpp startskip.cpp shortdeath.cpp slp_gamerva.cpp build\shortdeath_asm.obj || exit /b 1
build\slp_test.exe || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ skiploadprompt.cpp startskip.cpp shortdeath.cpp slp_gamerva.cpp || exit /b 1
link /nologo /DLL /OUT:build\Nioh3SkipLoadPrompt.dll /PDB:build\Nioh3SkipLoadPrompt.pdb /DEBUG:FULL /OPT:REF /OPT:ICF build\skiploadprompt.obj build\startskip.obj build\shortdeath.obj build\slp_gamerva.obj build\shortdeath_asm.obj kernel32.lib user32.lib version.lib || exit /b 1
echo built %~dp0build\Nioh3SkipLoadPrompt.dll
exit /b 0
