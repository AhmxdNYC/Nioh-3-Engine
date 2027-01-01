@echo off
rem Nioh3StyleMeter.dll (TASK #196044; tools batch B: a user of the Frames / Combat tools and Core's tick, no host). The rank atlas incbin (style/*.png) is relative to this folder (the build runs here).
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
if not exist build mkdir build
rem what this mod's own manifest.ini has to say (that it parses is the core's test)
py -I "%~dp0tests\manifest_test.py" || (echo ERROR: manifest_test failed & exit /b 1)
rem human 2026-12-19: loaded = on, the Mods page is the only on/off (shared/meter_onoff_calc.h; also used by DpsMeter and the frame meter)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 "%~dp0..\shared\tests\meter_onoff_test.c" -o "%~dp0build\meter_onoff_test.exe" || (echo ERROR: meter_onoff_test did not build & exit /b 1)
"%~dp0build\meter_onoff_test.exe" || (echo ERROR: meter_onoff_test failed & exit /b 1)
rem Boss Rush end card: the recent fight ring behind the "stylemeter" service (shared/sm_fight_log_calc.h)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 "%~dp0..\shared\tests\sm_fight_log_test.c" -o "%~dp0build\sm_fight_log_test.exe" || (echo ERROR: sm_fight_log_test did not build & exit /b 1)
"%~dp0build\sm_fight_log_test.exe" || (echo ERROR: sm_fight_log_test failed & exit /b 1)
rem the card grade rules, also the Boss Rush whole-run rank (style_result.h SrGradeTime, the service's grade_run)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG "%~dp0tests\style_result_test.c" -o "%~dp0build\style_result_test.exe" || (echo ERROR: style_result_test did not build & exit /b 1)
"%~dp0build\style_result_test.exe" || (echo ERROR: style_result_test failed & exit /b 1)
rem the combos' services ("bossrush", "soulcores"): partner missing, loading later, another version (style_meter/style_combo.h)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG -Wall "%~dp0tests\style_combo_test.c" -o "%~dp0build\style_combo_test.exe" || (echo ERROR: style_combo_test did not build & exit /b 1)
"%~dp0build\style_combo_test.exe" || (echo ERROR: style_combo_test failed & exit /b 1)
rem [StyleMeter] PadPollFast: the shared pad snapshot (common/pad_poll.h, also Extra Weapons / DPS / Frame Meter); nothing else ran it
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG "%~dp0..\common\tests\pad_poll_test.c" -o "%~dp0build\pad_poll_test.exe" || (echo ERROR: pad_poll_test did not build & exit /b 1)
"%~dp0build\pad_poll_test.exe" || (echo ERROR: pad_poll_test failed & exit /b 1)
rem Page Provider kit (shared/page_kit.h) and the Best scores pages ("page.StyleMeter", style_meter/sm_pages.h)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -Wall -Wno-unused-function "%~dp0..\shared\tests\page_kit_test.c" -o "%~dp0build\page_kit_test.exe" || (echo ERROR: page_kit_test did not build & exit /b 1)
"%~dp0build\page_kit_test.exe" || (echo ERROR: page_kit_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -std=c11 -Wall -Wno-unused-function "%~dp0tests\sm_pages_test.c" -o "%~dp0build\sm_pages_test.exe" || (echo ERROR: sm_pages_test did not build & exit /b 1)
"%~dp0build\sm_pages_test.exe" || (echo ERROR: sm_pages_test failed & exit /b 1)
rem the Ki-break grapple rule (common/kb_grapple_calc.h, the +GrapplePts watch this DLL runs on its own tick)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 "%~dp0..\common\tests\kb_grapple_test.c" -o "%~dp0build\kb_grapple_test.exe" || (echo ERROR: kb_grapple_test did not build & exit /b 1)
"%~dp0build\kb_grapple_test.exe" || (echo ERROR: kb_grapple_test failed & exit /b 1)
rem the Style Meter's unit tests (were in Training's tests folder, mostly never run; rule 12)
rem the meter core: ranks, points, pop-ups and motion (style_meter.h / style_meter_fx.h)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG "%~dp0tests\style_meter_test.c" -o "%~dp0build\style_meter_test.exe" || (echo ERROR: style_meter_test did not build & exit /b 1)
"%~dp0build\style_meter_test.exe" || (echo ERROR: style_meter_test failed & exit /b 1)
rem best scores per boss (style_scores.h)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG "%~dp0tests\style_scores_test.c" -o "%~dp0build\style_scores_test.exe" || (echo ERROR: style_scores_test did not build & exit /b 1)
"%~dp0build\style_scores_test.exe" || (echo ERROR: style_scores_test failed & exit /b 1)
rem displacement bonus (style_displace.h)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG "%~dp0tests\style_displace_test.c" -o "%~dp0build\style_displace_test.exe" || (echo ERROR: style_displace_test did not build & exit /b 1)
"%~dp0build\style_displace_test.exe" || (echo ERROR: style_displace_test failed & exit /b 1)
rem near-miss dodges (style_dodge_near.h)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG "%~dp0tests\style_dodge_near_test.c" -o "%~dp0build\style_dodge_near_test.exe" || (echo ERROR: style_dodge_near_test did not build & exit /b 1)
"%~dp0build\style_dodge_near_test.exe" || (echo ERROR: style_dodge_near_test failed & exit /b 1)
rem gap closers (style_gap.h)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG "%~dp0tests\style_gap_test.c" -o "%~dp0build\style_gap_test.exe" || (echo ERROR: style_gap_test did not build & exit /b 1)
"%~dp0build\style_gap_test.exe" || (echo ERROR: style_gap_test failed & exit /b 1)
rem Juggle Combo! (style_juggle.h)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG "%~dp0tests\style_juggle_test.c" -o "%~dp0build\style_juggle_test.exe" || (echo ERROR: style_juggle_test did not build & exit /b 1)
"%~dp0build\style_juggle_test.exe" || (echo ERROR: style_juggle_test failed & exit /b 1)
rem one bonus per soul core used (style_soul.h)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG -Wall "%~dp0tests\style_soul_test.c" -o "%~dp0build\style_soul_test.exe" || (echo ERROR: style_soul_test did not build & exit /b 1)
"%~dp0build\style_soul_test.exe" || (echo ERROR: style_soul_test failed & exit /b 1)
rem no game function on a boss that was removed
py "%~dp0tests\gone_actor_test.py" || (echo ERROR: gone_actor_test failed & exit /b 1)
rem jump attacks (style_jump.h)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG "%~dp0tests\style_jump_test.c" -o "%~dp0build\style_jump_test.exe" || (echo ERROR: style_jump_test did not build & exit /b 1)
"%~dp0build\style_jump_test.exe" || (echo ERROR: style_jump_test failed & exit /b 1)
rem [StyleMeter] KeyScanFast (style_keyscan.h)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG "%~dp0tests\style_keyscan_test.c" -o "%~dp0build\style_keyscan_test.exe" || (echo ERROR: style_keyscan_test did not build & exit /b 1)
"%~dp0build\style_keyscan_test.exe" || (echo ERROR: style_keyscan_test failed & exit /b 1)
rem the on / off shortcut (style_switch.h)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG -Wall "%~dp0tests\style_switch_test.c" -o "%~dp0build\style_switch_test.exe" || (echo ERROR: style_switch_test did not build & exit /b 1)
"%~dp0build\style_switch_test.exe" || (echo ERROR: style_switch_test failed & exit /b 1)
rem a fight that starts again (combat.round) leaves nothing of the last round in the meter
py -I "%~dp0tests\style_fresh_wiring_test.py" || (echo ERROR: style_fresh_wiring_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG "%~dp0tests\style_fresh_test.c" -o "%~dp0build\style_fresh_test.exe" || (echo ERROR: style_fresh_test did not build & exit /b 1)
"%~dp0build\style_fresh_test.exe" || (echo ERROR: style_fresh_test failed & exit /b 1)
rem crouch (TMTM) cancel counter (common/tmtm.h, also the crouch cancel trainer's); was Training's tests/style_tmtm_test.c, never run
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -O0 -UNDEBUG "%~dp0..\common\tests\tmtm_test.c" -o "%~dp0build\tmtm_test.exe" || (echo ERROR: tmtm_test did not build & exit /b 1)
"%~dp0build\tmtm_test.exe" || (echo ERROR: tmtm_test failed & exit /b 1)
py -m ziglang cc -target x86_64-windows-gnu -mcx16 -shared -O2 -fms-extensions -Xclang -fasync-exceptions -Wall "%~dp0stylemeter.c" -o "%~dp0build\Nioh3StyleMeter.dll" -lgdi32 -lmsimg32 -lole32
set RC=%ERRORLEVEL%
if not %RC%==0 exit /b %RC%
echo built %~dp0build\Nioh3StyleMeter.dll
exit /b 0
