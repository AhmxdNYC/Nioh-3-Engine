@echo off
rem Double-click: the architecture window (docs\engineer\ARCH-TOOL.md). It ends when the window is closed.
setlocal
set "PY=py -3"
where py >nul 2>nul || set "PY=python"
%PY% -I "%~dp0arch.py" ui %* || (pause & exit /b 1)
