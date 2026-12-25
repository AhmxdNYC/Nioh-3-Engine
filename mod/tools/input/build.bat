@echo off
rem Nioh3Input.dll - the Input tool (service "input", shared/abi/input_abi.h). Offline build. No install.
rem Checks: the pure rules, then the tool as a whole with a stand-in Core, XInput and keyboard (no real key or controller).
call "%~dp0..\..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
set CXF=-target x86_64-windows-gnu -mcx16 -fms-extensions -fno-exceptions -std=c++17 -Wall -Wno-unused-function
py -m ziglang c++ %CXF% -O1 -UNDEBUG tests\input_calc_test.cpp -o build\input_calc_test.exe || (echo ERROR: input_calc_test did not build & exit /b 1)
build\input_calc_test.exe || (echo ERROR: input_calc_test failed & exit /b 1)
py -m ziglang c++ %CXF% -O1 -UNDEBUG tests\key_names_test.cpp -o build\key_names_test.exe || (echo ERROR: key_names_test did not build & exit /b 1)
build\key_names_test.exe || (echo ERROR: key_names_test failed & exit /b 1)
py -m ziglang c++ %CXF% -O1 -UNDEBUG tests\input_tool_test.cpp -o build\input_tool_test.exe || (echo ERROR: input_tool_test did not build & exit /b 1)
build\input_tool_test.exe || (echo ERROR: input_tool_test failed & exit /b 1)
build\input_tool_test.exe off || (echo ERROR: input_tool_test off failed & exit /b 1)
build\input_tool_test.exe search || (echo ERROR: input_tool_test search failed & exit /b 1)
py -m ziglang c++ %CXF% -shared -O2 -fvisibility=hidden input.cpp -o build\Nioh3Input.dll || exit /b 1
echo built %~dp0build\Nioh3Input.dll
exit /b 0
