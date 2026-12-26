@echo off
rem Nioh3Reports.dll - the Reports tool (service "reports", shared/abi/reports_abi.h). Offline build and tests. No install, no network.
rem The longer tests are in tools/fastrel/suites.json (reports:*).
call "%~dp0..\..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
where cl >nul 2>nul && goto :have
if exist "%~dp0..\..\..\tools\msvc\setup_x64.bat" call "%~dp0..\..\..\tools\msvc\setup_x64.bat"
:have
where cl >nul 2>nul || (echo ERROR: no MSVC toolchain found & exit /b 1)
if not exist build\t mkdir build\t
for %%t in (sections heartbeat stall stallip report_state_calc roster_path build_name supported side_logs logtag_strip) do (
    cl /nologo /Od /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /Fobuild\t\ /Febuild\%%t_test.exe tests\%%t_test.cpp || exit /b 1
    build\%%t_test.exe || exit /b 1
)
cl /nologo /EHsc /std:c++17 /W3 /DUNICODE /D_UNICODE /Fobuild\t\ /Febuild\devremoved_test.exe tests\devremoved_test.cpp src\devremoved.cpp || exit /b 1
build\devremoved_test.exe || exit /b 1
cl /nologo /std:c11 /W4 /MT /Fobuild\t\ /Febuild\abort_c_test.exe tests\abort_test.c || exit /b 1
build\abort_c_test.exe || exit /b 1
cl /nologo /EHsc /std:c++17 /W4 /wd4297 /MT /Fobuild\t\ /Febuild\abort_cpp_test.exe tests\abort_test.cpp || exit /b 1
build\abort_cpp_test.exe || exit /b 1
rem version resource: CompanyName marks our mods for crashblame (#94704)
rc /nologo /fo build\nioh3_version.res ..\..\shared\nioh3_version.rc || exit /b 1
cl /nologo /c /MP /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /Fobuild\ reports.cpp ^
   src\crashreport.cpp src\crashupload.cpp src\crashblame.cpp src\devremoved.cpp src\reportsend.cpp src\heartbeat.cpp || exit /b 1
link /nologo /DLL /OUT:build\Nioh3Reports.dll /PDB:build\Nioh3Reports.pdb /DEBUG:FULL /OPT:REF /OPT:ICF build\reports.obj build\crashreport.obj ^
   build\crashupload.obj build\crashblame.obj build\devremoved.obj build\reportsend.obj build\heartbeat.obj build\nioh3_version.res ^
   kernel32.lib user32.lib shell32.lib winhttp.lib advapi32.lib bcrypt.lib version.lib || exit /b 1
echo built %~dp0build\Nioh3Reports.dll
exit /b 0
