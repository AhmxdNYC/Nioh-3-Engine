@echo off
rem Nioh3EnemyAI.dll (TASK #195909). Same zig/clang target as Nioh3Training.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
py -m ziglang cc -target x86_64-windows-gnu -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall enemyai.c -o build\Nioh3EnemyAI.dll
if errorlevel 1 exit /b 1
echo built %~dp0build\Nioh3EnemyAI.dll
exit /b 0
