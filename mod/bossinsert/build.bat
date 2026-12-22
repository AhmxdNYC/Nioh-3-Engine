@echo off
rem Nioh3BossInsert.dll (TASK #195783). Same zig/clang target as Nioh3Training and Nioh3DarkRealm.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall bossinsert.c -o build\Nioh3BossInsert.dll
if errorlevel 1 exit /b 1
rem the pure insert rules (boss_insert.h): fires once per mission load after the ready gate + settle, re-arms, keeps a kept actor; bar rows
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O1 -Wall -Wno-unused-function tests/boss_insert_test.c -o build/boss_insert_test.exe
if errorlevel 1 (echo ERROR: boss_insert_test did not build & exit /b 1)
build\boss_insert_test.exe >build\boss_insert_test.out
if errorlevel 1 (type build\boss_insert_test.out & echo ERROR: boss_insert_test failed & exit /b 1)
echo built %~dp0build\Nioh3BossInsert.dll
exit /b 0
