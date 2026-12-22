@echo off
cd /d "%~dp0..\.."
call "tools\msvc\setup_x64.bat" >nul
if not exist mod\saves\build mkdir mod\saves\build
cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE mod\saves\tests\savefiles_harness.cpp /Fomod\saves\build\savefiles_harness.obj /Femod\saves\build\savefiles_harness.exe /link kernel32.lib user32.lib shell32.lib
if errorlevel 1 exit /b 1
rem the harness fills blank paths from LOCALAPPDATA: never the real save folder
set "LOCALAPPDATA=%TEMP%\n3saves-none"
mod\saves\build\savefiles_harness.exe
