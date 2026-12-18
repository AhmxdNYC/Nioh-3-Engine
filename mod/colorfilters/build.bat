@echo off
rem Nioh3ColorFilters.dll (TASK #196173). Offline build. No install.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
py -m ziglang c++ -target x86_64-windows-gnu -shared -O2 -std=c++17 -fms-extensions -Xclang -fasync-exceptions -Wall colorfilters.cpp -o build\Nioh3ColorFilters.dll
if errorlevel 1 exit /b 1
echo built %~dp0build\Nioh3ColorFilters.dll
exit /b 0
