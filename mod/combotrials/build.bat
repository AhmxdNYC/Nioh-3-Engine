@echo off
rem Nioh3ComboTrials.dll - Combo Trials (a mod of its own; one hook: the ghost, ct_ghost.h). Offline build. No install.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
set CXF=-target x86_64-windows-gnu -mcx16 -fms-extensions -fno-exceptions -Xclang -fasync-exceptions -std=c++17 -Wall -Wno-unused-function -Wno-implicit-function-declaration
rem buttons, the recorder on real moves, the trial file and everything that must be refused, the settings against manifest.ini and the shipped ini
py -m ziglang c++ %CXF% -O1 -UNDEBUG tests\ct_calc_test.cpp -o build\ct_calc_test.exe || (echo ERROR: ct_calc_test did not build & exit /b 1)
build\ct_calc_test.exe . || (echo ERROR: ct_calc_test failed & exit /b 1)
rem playing a trial: right, too early, too late, wrong move, and going on after it
py -m ziglang c++ %CXF% -O1 -UNDEBUG tests\ct_play_test.cpp -o build\ct_play_test.exe || (echo ERROR: ct_play_test did not build & exit /b 1)
build\ct_play_test.exe || (echo ERROR: ct_play_test failed & exit /b 1)
rem "One by one": which presses the game gets, and when it stands still
py -m ziglang c++ %CXF% -O1 -UNDEBUG tests\ct_one_test.cpp -o build\ct_one_test.exe || (echo ERROR: ct_one_test did not build & exit /b 1)
build\ct_one_test.exe || (echo ERROR: ct_one_test failed & exit /b 1)
rem "Show me": the trial laid out in time again, performed and judged at several frame rates
py -m ziglang c++ %CXF% -O1 -UNDEBUG tests\ct_show_test.cpp -o build\ct_show_test.exe || (echo ERROR: ct_show_test did not build & exit /b 1)
build\ct_show_test.exe || (echo ERROR: ct_show_test failed & exit /b 1)
rem the ghost: its poses, its file and everything that must be refused
py -m ziglang c++ %CXF% -O1 -UNDEBUG tests\ct_ghost_test.cpp -o build\ct_ghost_test.exe || (echo ERROR: ct_ghost_test did not build & exit /b 1)
build\ct_ghost_test.exe || (echo ERROR: ct_ghost_test failed & exit /b 1)
rem a trial as a code to copy and paste: there and back, chat programs, broken and forged codes
py -m ziglang c++ %CXF% -O1 -UNDEBUG tests\ct_code_test.cpp -o build\ct_code_test.exe || (echo ERROR: ct_code_test did not build & exit /b 1)
build\ct_code_test.exe || (echo ERROR: ct_code_test failed & exit /b 1)
rem the trials folder: files dropped in, bad ones, saving, renaming, deleting
py -m ziglang c++ %CXF% -O1 -UNDEBUG tests\ct_files_test.cpp -o build\ct_files_test.exe || (echo ERROR: ct_files_test did not build & exit /b 1)
build\ct_files_test.exe || (echo ERROR: ct_files_test failed & exit /b 1)
rem the strip at every size
py -m ziglang c++ %CXF% -O1 -UNDEBUG tests\ct_draw_test.cpp -o build\ct_draw_test.exe -lgdi32 || (echo ERROR: ct_draw_test did not build & exit /b 1)
build\ct_draw_test.exe || (echo ERROR: ct_draw_test failed & exit /b 1)
rem its places in the game's code, on the game dumps
py -I tests\ct_patterns_test.py || (echo ERROR: ct_patterns_test failed & exit /b 1)
rem the whole mod with stand-in tools: a recording, playing it, the freeze, the page, and every partner missing
py -m ziglang c++ %CXF% -O1 -UNDEBUG tests\ct_mod_test.cpp -o build\ct_mod_test.exe -lgdi32 || (echo ERROR: ct_mod_test did not build & exit /b 1)
build\ct_mod_test.exe || (echo ERROR: ct_mod_test failed & exit /b 1)
py -m ziglang c++ %CXF% -shared -O2 -fvisibility=hidden combotrials.cpp -o build\Nioh3ComboTrials.dll -lgdi32
set RC=%ERRORLEVEL%
if not %RC%==0 exit /b %RC%
echo built %~dp0build\Nioh3ComboTrials.dll
exit /b 0
