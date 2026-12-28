@echo off
rem Nioh3Roguelike.dll - Roguelike (a mod of its own): compiles and runs its tests, then builds the DLL. Offline, no install.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
if not defined MSVC_SETUP set "MSVC_SETUP=%~dp0..\..\tools\msvc\setup_x64.bat"
where cl >nul 2>nul || call "%MSVC_SETUP%" || goto nocl
rem the manifest against the page and the shipped ini
py -I tests\manifest_test.py || goto bad
set CLF=/nologo /std:c++17 /EHsc /O2 /W4 /WX /utf-8
rem the moves on the screen: what stands there, the picture (build\rl_moves_test.exe D:\pics writes them), and the place it looks for in the game
cl %CLF% /wd4505 tests\rl_moves_test.cpp /Fobuild\rl_moves_test.obj /Febuild\rl_moves_test.exe /link gdi32.lib user32.lib || goto bad
build\rl_moves_test.exe || goto bad
py -I tests\rl_moves_patterns_test.py || goto bad
rem the orders for the game side
cl %CLF% tests\rl_item_test.cpp /Fobuild\rl_item_test.obj /Febuild\rl_item_test.exe || goto bad
build\rl_item_test.exe || goto bad
rem meta-progression (Embers, upgrades, milestones, refunds)
cl %CLF% tests\rl_meta_test.cpp /Fobuild\rl_meta_test.obj /Febuild\rl_meta_test.exe || goto bad
build\rl_meta_test.exe || goto bad
rem the kit that hands out gear, skills and stats; its finder on real dumps, where they are (the places themselves: py -I tests\rl_kit_patterns_test.py)
cl %CLF% tests\rl_kit_test.cpp /Fobuild\rl_kit_test.obj /Febuild\rl_kit_test.exe /link user32.lib || goto bad
build\rl_kit_test.exe D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe D:\nioh3-re\exe-baseline-pre-dlc2-e22c4a63\Nioh3.dump.exe || goto bad
rem the moves a run starts with and learns: every weapon, the pace over whole runs, the one that is shown big until he can do it
cl %CLF% tests\rl_learn_test.cpp /Fobuild\rl_learn_test.obj /Febuild\rl_learn_test.exe || goto bad
build\rl_learn_test.exe || goto bad
rem the tables, the rooms, taking things; "." = this folder, for rl_enemies.tsv
cl %CLF% tests\rl_content_test.cpp /Fobuild\rl_content_test.obj /Febuild\rl_content_test.exe || goto bad
build\rl_content_test.exe . || goto bad
rem the wave fights
cl %CLF% tests\rl_ambush_test.cpp /Fobuild\rl_ambush_test.obj /Febuild\rl_ambush_test.exe || goto bad
build\rl_ambush_test.exe || goto bad
rem the maps and arenas of a run (against the shipped boss catalogue: mod\tests\contracts)
cl %CLF% tests\rl_acts_test.cpp /Fobuild\rl_acts_test.obj /Febuild\rl_acts_test.exe || goto bad
build\rl_acts_test.exe || goto bad
rem the wave fights
cl %CLF% tests\rl_ambush_test.cpp /Fobuild\rl_ambush_test.obj /Febuild\rl_ambush_test.exe || goto bad
build\rl_ambush_test.exe || goto bad
rem thousands of runs without the game
cl %CLF% tests\rl_sim_test.cpp /Fobuild\rl_sim_test.obj /Febuild\rl_sim_test.exe || goto bad
build\rl_sim_test.exe || goto bad
rem what the run loop decides without the game
cl %CLF% tests\rl_driver_calc_test.cpp /Fobuild\rl_driver_calc_test.obj /Febuild\rl_driver_calc_test.exe || goto bad
build\rl_driver_calc_test.exe || goto bad
rem the Amrita shop: prices, offers, many simulated acts
cl %CLF% tests\rl_shop_test.cpp /Fobuild\rl_shop_test.obj /Febuild\rl_shop_test.exe || goto bad
build\rl_shop_test.exe || goto bad
rem whole runs through the real run loop in a stand-in game, built like the DLL will be (zig, because of the guarded reads)
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -O1 -UNDEBUG -fms-extensions -fno-exceptions -Xclang -fasync-exceptions -std=c++17 -Wall -Wno-unused-function tests\rl_driver_test.cpp -o build\rl_driver_test.exe -lgdi32 -luser32 || goto bad
build\rl_driver_test.exe || goto bad
rem The cards both ways to play share, and the boss run's own (common\run_cards*.h, common\boss_run\bossrush_picks_calc.h): the run code, the score, health / Ki steps and their way back (pure logic), and the picture (drawn into memory)
cl %CLF% /I.. /Fobuild\rush_picks_test.obj /Febuild\rush_picks_test.exe ..\common\tests\rush_picks_test.cpp || goto bad
build\rush_picks_test.exe || goto bad
cl %CLF% /I.. /Fobuild\rush_picks_weird_test.obj /Febuild\rush_picks_weird_test.exe ..\common\tests\rush_picks_weird_test.cpp || goto bad
build\rush_picks_weird_test.exe || goto bad
cl %CLF% /I.. /Fobuild\rush_picks_build_test.obj /Febuild\rush_picks_build_test.exe ..\common\tests\rush_picks_build_test.cpp || goto bad
build\rush_picks_build_test.exe || goto bad
cl %CLF% /I.. /Fobuild\rush_picks_offer_test.obj /Febuild\rush_picks_offer_test.exe ..\common\tests\rush_picks_offer_test.cpp || goto bad
build\rush_picks_offer_test.exe || goto bad
cl %CLF% /I.. /Fobuild\player_style_test.obj /Febuild\player_style_test.exe ..\common\tests\player_style_test.cpp || goto bad
build\player_style_test.exe || goto bad
cl %CLF% /wd4505 /I.. /Fobuild\rush_picks_draw_test.obj /Febuild\rush_picks_draw_test.exe ..\common\tests\rush_picks_draw_test.cpp gdi32.lib user32.lib || goto bad
build\rush_picks_draw_test.exe || goto bad
rem which cards suit the player's own build
cl %CLF% /I.. /Fobuild\run_cards_own_test.obj /Febuild\run_cards_own_test.exe ..\common\tests\run_cards_own_test.cpp || goto bad
build\run_cards_own_test.exe || goto bad
rem the same cards in a run of rooms, and the game side in a small stand-in game
cl %CLF% /I.. /Fobuild\run_cards_rooms_test.obj /Febuild\run_cards_rooms_test.exe ..\common\tests\run_cards_rooms_test.cpp || goto bad
build\run_cards_rooms_test.exe || goto bad
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -O1 -UNDEBUG -fms-extensions -fno-exceptions -Xclang -fasync-exceptions -std=c++17 -Wall -Wno-unused-function ..\common\tests\run_cards_game_test.cpp -o build\run_cards_game_test.exe -lgdi32 -luser32 || goto bad
build\run_cards_game_test.exe || goto bad
rem the boss run's arenas
cl %CLF% /I.. /Fobuild\boss_run_acts_test.obj /Febuild\boss_run_acts_test.exe ..\common\tests\boss_run_acts_test.cpp || goto bad
build\boss_run_acts_test.exe || goto bad
rem the setup as a code
cl %CLF% /wd4505 tests\rl_share_test.cpp /Fobuild\rl_share_test.obj /Febuild\rl_share_test.exe || goto bad
build\rl_share_test.exe || goto bad
rem one tab for both ways to play
cl %CLF% tests\rl_play_test.cpp /Fobuild\rl_play_test.obj /Febuild\rl_play_test.exe /link gdi32.lib user32.lib || goto bad
build\rl_play_test.exe || goto bad
rem the page as the menu calls it, the records, the pictures; with a folder name it writes them there: build\rl_page_test.exe D:\pics
cl %CLF% tests\rl_page_test.cpp /Fobuild\rl_page_test.obj /Febuild\rl_page_test.exe /link gdi32.lib user32.lib || goto bad
build\rl_page_test.exe || goto bad
rem a stand-in mod with the real page for the menu's own test (Nioh3EngineFix\tests\run_menu_look_test.py). Not shipped
cl %CLF% /LD tests\rl_page_look.cpp /Fobuild\rl_page_look.obj /Febuild\rl_page_look.dll /link gdi32.lib user32.lib || goto bad
rem the DLL
py -m ziglang c++ -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -fno-exceptions -Xclang -fasync-exceptions -std=c++17 -Wall -Wno-unused-function -fvisibility=hidden roguelike.cpp -o build\Nioh3Roguelike.dll -lgdi32 -luser32 || goto bad
echo built %~dp0build\Nioh3Roguelike.dll
exit /b 0
:nocl
echo ERROR: no compiler, set MSVC_SETUP
exit /b 1
:bad
echo ERROR: the step above failed
exit /b 1
