@echo off
rem Nioh3FpsShaders.dll - Shader Optimizer (a mod of its own). Offline build. No install.
rem Shader-file swap at start; ShaderSwap / ShaderHot on the Pso tool (Mods\Tools\Pso). It hooks nothing itself.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
set QG_BUILD_NOWAIT=1
if exist "%~dp0..\..\tools\msvc\setup_x64.bat" (
    call "%~dp0..\..\tools\msvc\setup_x64.bat"
) else (
    call "tools\msvc\setup_x64.bat"
)
where cl >nul 2>nul || (echo ERROR: no MSVC toolchain found & exit /b 1)
if not exist build mkdir build
set "CF=/nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
set "CT=/nologo /EHsc /std:c++17 /W4 /WX /DUNICODE /D_UNICODE /Fobuild\"
rem its own ini and its rows as a page section (common/catsec*.h over fs_catalog_gen.h), the swap / twin rules, the name of a set
cl %CT% /Febuild\fs_ini_test.exe tests\fs_ini_test.cpp || exit /b 1
build\fs_ini_test.exe || exit /b 1
cl %CT% /Febuild\fs_swap_calc_test.exe tests\fs_swap_calc_test.cpp || exit /b 1
build\fs_swap_calc_test.exe || exit /b 1
cl /nologo /W4 /Febuild\shader_set_name_test.exe /Fobuild\ ..\common\tests\shader_set_name_test.c || exit /b 1
build\shader_set_name_test.exe || exit /b 1
cl %CF% /Fobuild\ fpsshader.cpp shaderfile.cpp fs_plan.cpp fs_swap.cpp fs_hot.cpp || exit /b 1
rc /nologo /fo build\shaderfile.res shaderfile.rc || exit /b 1
link /nologo /DLL /OUT:build\Nioh3FpsShaders.dll /PDB:build\Nioh3FpsShaders.pdb /DEBUG:FULL /OPT:REF /OPT:ICF ^
    build\fpsshader.obj build\shaderfile.obj build\shaderfile.res build\fs_plan.obj build\fs_swap.obj build\fs_hot.obj ^
    kernel32.lib user32.lib advapi32.lib psapi.lib || exit /b 1
rem the shader-file swap rules over temp folders (also run by release/tests/test_shaderfile_e2e.py)
cl %CT% /Febuild\shaderfile_test.exe tests\shaderfile_test.cpp shaderfile.cpp || exit /b 1
build\shaderfile_test.exe || exit /b 1
echo built %~dp0build\Nioh3FpsShaders.dll
exit /b 0
