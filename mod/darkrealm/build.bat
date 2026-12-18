@echo off
rem Nioh3DarkRealm.dll (step 4c, TASK #195675). Same zig/clang target as Nioh3Training.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
py -m ziglang cc -target x86_64-windows-gnu -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall darkrealm.c -o build\Nioh3DarkRealm.dll
if errorlevel 1 exit /b 1
echo built %~dp0build\Nioh3DarkRealm.dll
exit /b 0
