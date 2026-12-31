@echo off
rem Nioh3SoulCores.dll (TASK #195806; tools plan S25: the whole Soul Cores feature, Boss Rematch and Training not needed).
rem Static libstdc++ / libgcc: the game folder does not ship those DLLs.
rem C side: crouchcancel.c (plain C) + soulcores.cpp (the swap, common/gamerva.h). C++ side (shared/gamerva.h, own sites / rvas):
rem sc_base, sc_sites, sc_hooks, sc_gamerva, forms (the form hooks), sc_commands, sc_menu (the tab), sc_overlay, sc_dlc.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
set "PYX=py -I"
where py >nul 2>nul || set "PYX=python -I"
%PYX% tools\gen_shipped_ini.py --check || exit /b 1
rem #anybuild (rule 5): the C++ Grva table (rvas.json -> sc_rvas_gen.h) covers every fixed RVA of these sources, and every
rem rvas.json / sc_sites_gen.h pattern is unique on 3.00.01 + 3.00.02 (skips without the dumps)
%PYX% tools\gen_rvas.py --check || exit /b 1
%PYX% "%~dp0..\..\tools\anybuild_patterns.py" --name SoulCores --rvas mod/soulcores/rvas.json --sites mod/soulcores/sc_sites_gen.h || exit /b 1
rem The C++ form TUs came from MSVC (Boss Rematch) and lean on SEH (__try reads of game memory). zig's clang for x86_64-windows-gnu
rem (-fasync-exceptions) is not safe for that code when optimized: an __except block reads locals from registers the fault clobbered,
rem and an inlined __try resumes at the wrong place (tests\seh_inline_test.cpp, built with the same flags, must pass); with C++
rem exceptions on it crashes the compiler. So: SEH TUs (SCX) at -O0 (no UBSan: zig turns it on at -O0, the DLL has no runtime for it), the rest (CXF) at -O2, all -fno-exceptions.
rem soulcores.cpp keeps Training's C style (every __try function noinline, nothing used in its __except).
set CXW=-target x86_64-windows-gnu -mcx16 -fno-exceptions -fms-extensions -Xclang -fasync-exceptions -std=c++17 -Wall -Wno-unused-function -fvisibility=hidden
set SCX=-O0 -fno-sanitize=all %CXW%
set CXF=-O2 %CXW%
set CXC=-target x86_64-windows-gnu -mcx16 -O2 -fms-extensions -Xclang -fasync-exceptions -std=c++17 -Wall -Wno-unused-function -fvisibility=hidden
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -c -O2 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function crouchcancel.c -o build\crouchcancel.o || exit /b 1
py -m ziglang c++ %CXC% -c soulcores.cpp -o build\soulcores.o || exit /b 1
for %%f in (sc_base sc_sites forms sc_commands sc_dlc) do (
    py -m ziglang c++ %SCX% -c %%f.cpp -o build\%%f.o || exit /b 1
)
for %%f in (sc_hooks sc_gamerva sc_menu sc_overlay sc_remote) do (
    py -m ziglang c++ %CXF% -c %%f.cpp -o build\%%f.o || exit /b 1
)
rem zig windows-gnu does not take --exclude-all-symbols or -static-libstdc++. -fvisibility=hidden plus dllexport keeps the exports.
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -shared -O2 build\soulcores.o build\sc_base.o build\sc_sites.o build\sc_hooks.o build\sc_gamerva.o build\forms.o build\sc_commands.o build\sc_menu.o build\sc_overlay.o build\sc_dlc.o build\sc_remote.o build\crouchcancel.o -o build\Nioh3SoulCores.dll -lgdi32 -lmsimg32 -luser32 || exit /b 1
rem what this mod's own manifest.ini has to say (that it parses is the core's test)
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
rem the SEH guard, built with the form TUs' flags
py -m ziglang c++ %SCX% tests\seh_inline_test.cpp -o build\seh_inline_test.exe || exit /b 1
build\seh_inline_test.exe || exit /b 1
rem pure logic + the shipped ini on a temp file (rule 8)
for %%t in (second_press_test soul_damage_test sc_ini_shipped_test sc_dlc_calc_test form_tab_chord_test soul_core_api_test seal_data_hits_test seal_live_done_test steer_wall_test) do (
    py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -std=c++17 -O1 -fms-extensions tests\%%t.cpp -o build\%%t.exe || exit /b 1
    build\%%t.exe >build\%%t.txt 2>&1 || (type build\%%t.txt & echo FAIL %%t & exit /b 1)
)
rem ComputeMotionSpeed 134E68 shared with the Combat tool: both load orders with the real resolver, and its pattern on the game dumps
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -std=c++17 -O1 -fno-sanitize=all -fms-extensions -Xclang -fasync-exceptions -fno-exceptions -Wno-unused-function tests\speed_site_test.cpp sc_gamerva.cpp -o build\speed_site_test.exe || exit /b 1
build\speed_site_test.exe >build\speed_site_test.txt 2>&1 || (type build\speed_site_test.txt & echo FAIL speed_site_test & exit /b 1)
%PYX% tests\speed_site_dumps.py || exit /b 1
rem the crouch cancel trainer's pure part (crouch_cancel.h, moved from Training)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -Wall -UNDEBUG tests\crouch_cancel_test.c -o build\crouch_cancel_test.exe || exit /b 1
build\crouch_cancel_test.exe >build\crouch_cancel_test.txt 2>&1 || (type build\crouch_cancel_test.txt & echo FAIL crouch_cancel_test & exit /b 1)
rem the swap / name C parts (soul_cores/, moved from Training's tests): pure rules, then the swap against a fake game (SEH reads)
for %%t in (soul_core_name_test soul_core_swap_test) do (
    py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -Wall -UNDEBUG tests\%%t.c -o build\%%t.exe || exit /b 1
    build\%%t.exe >build\%%t.txt 2>&1 || (type build\%%t.txt & echo FAIL %%t & exit /b 1)
)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -fms-extensions -Xclang -fasync-exceptions -Wall -Wno-unused-function -UNDEBUG tests\soul_core_swap_harness.c -o build\soul_core_swap_harness.exe || exit /b 1
build\soul_core_swap_harness.exe >build\soul_core_swap_harness.txt 2>&1 || (type build\soul_core_swap_harness.txt & echo FAIL soul_core_swap_harness & exit /b 1)
rem the shipped [Spirit] defaults agree across the ini, the code fallbacks and the reset tables (moved from Boss Rematch)
%PYX% tests\sc_shipped_defaults_offline.py || exit /b 1
rem the production form code cut out at markers (zig / MSVC, slower): fastrel suite SoulCores:run_offline (tests\run_offline.py:
rem every *_offline.py + item29_hooks.py, all must pass)
echo built %~dp0build\Nioh3SoulCores.dll
exit /b 0
