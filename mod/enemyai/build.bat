@echo off
rem Nioh3EnemyAI.dll (TASK #195909). Same zig/clang target as Nioh3Training.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall enemyai.c -o build\Nioh3EnemyAI.dll
if errorlevel 1 exit /b 1
rem audit M11, and the rules of the AI overhaul (tests\ai) with its addresses against the game images (tests\ai_sites_test.py)
py -I tests\run_enemyai_tests.py
if errorlevel 1 (echo ERROR: run_enemyai_tests failed & exit /b 1)
echo built %~dp0build\Nioh3EnemyAI.dll
exit /b 0
