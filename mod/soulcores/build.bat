@echo off
rem Nioh3SoulCores.dll (TASK #195806). C++ so the tuning menu and soul_core_api.h compile in.
rem Static libstdc++ / libgcc: the game folder does not ship those DLLs.
rem TASK #197465: crouchcancel.c (the crouch cancel trainer, plain C) is compiled to an object and linked into the same DLL.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
py -m ziglang cc -target x86_64-windows-gnu -c -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function crouchcancel.c -o build\crouchcancel.o
if errorlevel 1 exit /b 1
rem zig windows-gnu does not take --exclude-all-symbols or -static-libstdc++. -fvisibility=hidden
rem plus dllexport keeps the exports. This TU imports no libstdc++ / libgcc.
py -m ziglang c++ -target x86_64-windows-gnu -shared -O2 -fms-extensions -Xclang -fasync-exceptions -std=c++17 -Wall -fvisibility=hidden soulcores.cpp build\crouchcancel.o -o build\Nioh3SoulCores.dll -lgdi32 -lmsimg32
if errorlevel 1 exit /b 1
echo built %~dp0build\Nioh3SoulCores.dll
exit /b 0
