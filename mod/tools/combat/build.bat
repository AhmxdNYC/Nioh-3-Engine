@echo off
rem Nioh3Combat.dll - the Combat tool (tools plan batch A1). Offline build. No install.
rem Gates: the pure rules (combat_calc, the Boss Rush timer / colours / real level), then the any-build pattern checks of every game
rem address the tool uses (dump part skipped when the dumps are absent), then the DLL.
call "%~dp0..\..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
for %%T in (combat_calc_test combat_foe_test combat_mind_test combat_judge_test rush_speed_test rush_beat_test rush_song_test rush_event_test rush_press_test rush_pick_test rush_mark_test rush_kicolor_test rush_reallevel_test combat_level_test combat_level_game_test decide_test hud_walk_test kistate_test) do (
  py -m ziglang cc -target x86_64-windows-gnu -mcx16 -fms-extensions -Xclang -fasync-exceptions -fno-sanitize=alignment -Wall tests/%%T.c -o build/%%T.exe || (echo ERROR: %%T did not build & exit /b 1)
  build\%%T.exe || (echo ERROR: %%T failed & exit /b 1)
)
py -I tests\rushki_patterns_test.py || (echo ERROR: rushki_patterns_test failed & exit /b 1)
rem #31 guard of the Ki row style hook (KiStyleHook): bad / faulting charParam never reaches or crashes KiBarStyle
py -I tests\ki31_guard_test.py || (echo ERROR: ki31_guard_test failed & exit /b 1)
py -I tests\rush_reallevel_patterns_test.py || (echo ERROR: rush_reallevel_patterns_test failed & exit /b 1)
rem how many attack at the same time: the two places that ask
py -I tests\run_turns_test.py || (echo ERROR: run_turns_test failed & exit /b 1)
rem the endless run: level -> health, attack and defence, the re-level and the attack countdown in all three dumps
py -I tests\run_level_patterns_test.py || (echo ERROR: run_level_patterns_test failed & exit /b 1)
rem N3CB_JUDGE: the lethal decision before the HP damage call stands exactly once before it, in every dump
py -I tests\judge_patterns_test.py || (echo ERROR: judge_patterns_test failed & exit /b 1)
py -I tests\grva_known_test.py || (echo ERROR: grva_known_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall combat.c -o build\Nioh3Combat.dll || exit /b 1
echo built %~dp0build\Nioh3Combat.dll
exit /b 0
