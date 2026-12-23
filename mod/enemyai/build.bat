@echo off
rem Nioh3EnemyAI.dll (TASK #195909). Same zig/clang target as Nioh3Training.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall enemyai.c -o build\Nioh3EnemyAI.dll || exit /b 1
rem audit M11: Training's EnemyAI exports answer -1 while this DLL is missing; BossAggro saves to Training's own ini
py -I tests\run_enemyai_tests.py || (echo ERROR: run_enemyai_tests failed & exit /b 1)
echo built %~dp0build\Nioh3EnemyAI.dll
exit /b 0
