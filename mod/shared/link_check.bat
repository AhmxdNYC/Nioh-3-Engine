@echo off
rem link_check.bat <folder of the mod> - first line of every build.bat: a link nobody declared stops the build (tools\build_link_check.py).
rem Without Python or without the check nothing is built: a build that was not checked must not look like one that was.
setlocal
set "LINKCHECK=%~dp0..\..\tools\build_link_check.py"
if not exist "%LINKCHECK%" echo ERROR: the link check is missing: tools\build_link_check.py. Put it back: git checkout HEAD -- tools. Build refused.& exit /b 1
set "LINKPY=py"
where py >nul 2>nul || set "LINKPY=python"
where %LINKPY% >nul 2>nul || (echo ERROR: Python not found, so the links of this mod cannot be checked. Install it from python.org. Build refused.& exit /b 1)
%LINKPY% -I -B "%LINKCHECK%" "%~1" && exit /b 0
echo Nothing was built: the link check above did not pass (exit %ERRORLEVEL%).
exit /b 1
