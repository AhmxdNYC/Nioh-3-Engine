@echo off
rem Nioh3Streaming.dll (TASK #196279). Offline build. No install.
rem Load, stream, and IO bodies. GF, W6, RWb and the VRR online disarm stay in EngineFix.
rem VirtualProtect goes through the host table. A missing DLL leaves loads stock.
setlocal
cd /d "%~dp0"
set QG_BUILD_NOWAIT=1
if exist "%~dp0..\..\tools\msvc\setup_x64.bat" (
    call "%~dp0..\..\tools\msvc\setup_x64.bat"
) else (
    call "tools\msvc\setup_x64.bat"
)
if errorlevel 1 exit /b 1
if not exist build mkdir build
if not exist build\libdeflate mkdir build\libdeflate
set "CF=/nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
rem audit #1: Streaming's own ini (st_ini_calc.h) and its rows as a page section (common/catsec*.h over st_catalog_gen.h)
cl /nologo /EHsc /std:c++17 /W4 /WX /DUNICODE /D_UNICODE /Febuild\st_ini_test.exe /Fobuild\st_ini_test.obj tests\st_ini_test.cpp
if errorlevel 1 exit /b 1
build\st_ini_test.exe
if errorlevel 1 exit /b 1
cl %CF% /Fobuild\ streaming.cpp
if errorlevel 1 exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /std:c11 /W3 /DNDEBUG /Fobuild\libdeflate\ ^
    ..\common\third_party\libdeflate\lib\deflate_decompress.c ^
    ..\common\third_party\libdeflate\lib\zlib_decompress.c ^
    ..\common\third_party\libdeflate\lib\adler32.c ^
    ..\common\third_party\libdeflate\lib\utils.c ^
    ..\common\third_party\libdeflate\lib\x86\cpu_features.c
if errorlevel 1 exit /b 1
cl %CF% /FI"%~dp0st_force.h" /Fobuild\ ^
    ..\loading\bootio.cpp ..\loading\ptstart.cpp ..\loading\loadmem.cpp ..\loading\loadonly.cpp ^
    ..\loading\loadstats.cpp ..\loading\zinflate.cpp ..\loading\readhook.cpp ..\loading\readprobe.cpp ^
    ..\loading\readfix.cpp ..\loading\prefetch.cpp
if errorlevel 1 exit /b 1
link /nologo /DLL /OUT:build\Nioh3Streaming.dll /PDB:build\Nioh3Streaming.pdb /DEBUG:FULL /OPT:REF /OPT:ICF ^
    build\streaming.obj build\bootio.obj build\ptstart.obj build\loadmem.obj build\loadonly.obj ^
    build\loadstats.obj build\zinflate.obj build\readhook.obj build\readprobe.obj build\readfix.obj build\prefetch.obj ^
    build\libdeflate\deflate_decompress.obj build\libdeflate\zlib_decompress.obj build\libdeflate\adler32.obj ^
    build\libdeflate\utils.obj build\libdeflate\cpu_features.obj ^
    kernel32.lib user32.lib advapi32.lib psapi.lib
if errorlevel 1 exit /b 1
echo built %~dp0build\Nioh3Streaming.dll
exit /b 0
