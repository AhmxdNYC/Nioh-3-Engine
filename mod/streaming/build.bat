@echo off
rem Nioh3Streaming.dll (TASK #196279; 2.0.28 standalone). Offline build. No install.
rem File reads, unpacking, boot-time IO patches, the load-memory sweeper and the load measurements. Compiles only mod/streaming
rem + infra (shared/, common/, n3engine core_api.h). EngineFix's own load code (GF / W6 / RWb during loads, PTS) stays there.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
set QG_BUILD_NOWAIT=1
if exist "%~dp0..\..\tools\msvc\setup_x64.bat" (
    call "%~dp0..\..\tools\msvc\setup_x64.bat"
) else if exist "tools\msvc\setup_x64.bat" (
    call "tools\msvc\setup_x64.bat"
)
where cl >nul 2>nul || (echo cl not found: run the MSVC setup first & exit /b 1)
if not exist build\t mkdir build\t
if not exist build\libdeflate mkdir build\libdeflate
where py >nul 2>nul && py -I tools\gen_rvas.py --check || exit /b 1
set "CF=/nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
cl %CF% /Fobuild\ streaming.cpp st_gamerva.cpp bootio.cpp loadmem.cpp loadstats.cpp zinflate.cpp ^
    readhook.cpp readprobe.cpp readfix.cpp prefetch.cpp openfiles.cpp proporder.cpp propplaces.cpp pageload.cpp loadphases.cpp loadend.cpp || exit /b 1
cl /nologo /c /O2 /MT /GS /Gy /Gw /std:c11 /W3 /DNDEBUG /Fobuild\libdeflate\ ^
    ..\common\third_party\libdeflate\lib\deflate_decompress.c ^
    ..\common\third_party\libdeflate\lib\zlib_decompress.c ^
    ..\common\third_party\libdeflate\lib\adler32.c ^
    ..\common\third_party\libdeflate\lib\utils.c ^
    ..\common\third_party\libdeflate\lib\x86\cpu_features.c || exit /b 1
link /nologo /DLL /OUT:build\Nioh3Streaming.dll /PDB:build\Nioh3Streaming.pdb /DEBUG:FULL /OPT:REF /OPT:ICF ^
    build\streaming.obj build\st_gamerva.obj build\bootio.obj build\loadmem.obj build\loadstats.obj build\zinflate.obj ^
    build\readhook.obj build\readprobe.obj build\readfix.obj build\prefetch.obj build\openfiles.obj build\proporder.obj build\propplaces.obj build\pageload.obj ^
    build\loadphases.obj build\loadend.obj ^
    build\libdeflate\deflate_decompress.obj build\libdeflate\zlib_decompress.obj build\libdeflate\adler32.obj ^
    build\libdeflate\utils.obj build\libdeflate\cpu_features.obj ^
    kernel32.lib user32.lib advapi32.lib psapi.lib version.lib || exit /b 1
echo built %~dp0build\Nioh3Streaming.dll

rem ---- offline tests (no game) ----
set "TF=/nologo /EHsc /std:c++17 /W4 /WX /DUNICODE /D_UNICODE /Fobuild\t\"
rem Nioh3Streaming.ini: every key the sources read, same defaults, none left in the engine
where py >nul 2>nul && py -I tests\test_st_ini.py || exit /b 1
rem its rows as a page section (common/catsec*.h over st_catalog_gen.h)
cl %TF% /Febuild\st_ini_test.exe tests\st_ini_test.cpp || exit /b 1
build\st_ini_test.exe || exit /b 1
rem start order with and without EngineFix
cl %TF% /Febuild\st_boot_calc_test.exe tests\st_boot_calc_test.cpp || exit /b 1
build\st_boot_calc_test.exe || exit /b 1
rem OpenFiles: the cap check's replacement run for real, the room test for a higher limit
cl %TF% /Febuild\openfiles_test.exe tests\openfiles_test.cpp || exit /b 1
build\openfiles_test.exe || exit /b 1
rem PageLoad: the two changed places run for real, the numbers of the "Pages:" line
cl %TF% /Febuild\pageload_test.exe tests\pageload_test.cpp || exit /b 1
build\pageload_test.exe || exit /b 1
rem PropOrder: nearest first in the loader's list, the code at the two places run for real
cl %TF% /Febuild\proporder_test.exe tests\proporder_test.cpp || exit /b 1
build\proporder_test.exe || exit /b 1
rem PropPlaces: the replaced instructions run for real beside the game's own, when the bigger number counts
cl %TF% /Febuild\propplaces_test.exe tests\propplaces_test.cpp || exit /b 1
build\propplaces_test.exe || exit /b 1
rem PropSteps: a made-up loader with its two lists, files and a loading screen; the lines; what it costs
cl %TF% /O2 /Febuild\propsteps_test.exe tests\propsteps_test.cpp || exit /b 1
build\propsteps_test.exe || exit /b 1
rem ShortLoadEnd: the bytes and times it checks, the changed place run for real
cl %TF% /Febuild\loadend_test.exe tests\loadend_test.cpp || exit /b 1
build\loadend_test.exe || exit /b 1
rem LoadPhases: phases of a start, a load with a tip page and a fast travel
cl %TF% /Febuild\loadphases_test.exe tests\loadphases_test.cpp || exit /b 1
build\loadphases_test.exe || exit /b 1
exit /b 0
