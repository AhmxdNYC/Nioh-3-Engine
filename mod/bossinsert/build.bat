@echo off
rem Nioh3BossInsert.dll (TASK #195783). Same zig/clang target as Nioh3Training and Nioh3DarkRealm.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
py -m ziglang cc -target x86_64-windows-gnu -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall bossinsert.c -o build\Nioh3BossInsert.dll
if errorlevel 1 exit /b 1
echo built %~dp0build\Nioh3BossInsert.dll
exit /b 0
