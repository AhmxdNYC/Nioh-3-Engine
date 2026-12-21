@echo off
rem build_install_merged.cmd (2026-12-21): builds every module of the merged Main-AI-Overhaul (arch-2.0.28 + AI overhaul),
rem installs it into the game with the repo's own installer (release\install_mod.py: it backs up your saves and every file it replaces,
rem keeps your .ini settings, retires the old-layout files), then moves the leftover files out of the game folder into
rem Nioh3-Modding-Local\archive\game-root-2026-12-21 (nothing is deleted). Nioh3Training_action_records.tsv is left alone (HELD).
setlocal EnableExtensions
cd /d "%~dp0"
set "ROOT=%CD%"
set "GAME=C:\Program Files (x86)\Steam\steamapps\common\Nioh3"
set "ARC=%GAME%\Nioh3-Modding-Local\archive\game-root-2026-12-21"
set "LOGS=%ROOT%\build\merged_logs"
set "PKG=%ROOT%\build\merged_pkg"
set QG_BUILD_NOWAIT=1
tasklist /fi "imagename eq Nioh3.exe" | find /i "Nioh3.exe" >nul && (echo Close Nioh 3 first. Nothing changed. & goto :end)
for /f %%b in ('git rev-parse --abbrev-ref HEAD') do set "BR=%%b"
if not "%BR%"=="Main-AI-Overhaul" (echo Not on Main-AI-Overhaul ^(on %BR%^). Nothing changed. & goto :end)
if exist ".git\MERGE_HEAD" (echo A merge is still in progress. Nothing changed. & goto :end)
where py >nul 2>nul || (echo The py launcher is missing ^(python.org installer^). Nothing changed. & goto :end)
echo [1/5] Python packages (zig compiler, pefile, capstone, numpy)
py -m pip install --user -q --disable-pip-version-check ziglang pefile capstone numpy || goto :fail
if not exist "tools\msvc\setup_x64.bat" (
  echo [ ] creating tools\msvc\setup_x64.bat ^(machine-local MSVC shim, git-ignored^)
  mkdir "tools\msvc" 2>nul
)
if not exist "tools\msvc\setup_x64.bat" copy /y "%~dp0build_install_merged.shim" "tools\msvc\setup_x64.bat" >nul
if not exist "tools\msvc\setup_x64.bat" (echo Could not create tools\msvc\setup_x64.bat. & goto :fail)
call "tools\msvc\setup_x64.bat" || goto :fail
cd /d "%ROOT%"
if exist "%LOGS%" rmdir /s /q "%LOGS%"
mkdir "%LOGS%"
echo [2/5] Building 27 modules (logs: build\merged_logs)
echo   - n3engine
call "%ROOT%\mod\n3engine\build.bat" > "%LOGS%\n3engine.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: n3engine. Last lines of build\merged_logs\n3engine.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\n3engine.log'" & goto :fail)
cd /d "%ROOT%"
echo   - colorfilters
call "%ROOT%\mod\colorfilters\build.bat" > "%LOGS%\colorfilters.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: colorfilters. Last lines of build\merged_logs\colorfilters.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\colorfilters.log'" & goto :fail)
cd /d "%ROOT%"
echo   - weather
call "%ROOT%\mod\weather\build.bat" > "%LOGS%\weather.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: weather. Last lines of build\merged_logs\weather.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\weather.log'" & goto :fail)
cd /d "%ROOT%"
echo   - diagnostics
call "%ROOT%\mod\diagnostics\build.bat" > "%LOGS%\diagnostics.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: diagnostics. Last lines of build\merged_logs\diagnostics.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\diagnostics.log'" & goto :fail)
cd /d "%ROOT%"
echo   - framepacing
call "%ROOT%\mod\framepacing\build.bat" > "%LOGS%\framepacing.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: framepacing. Last lines of build\merged_logs\framepacing.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\framepacing.log'" & goto :fail)
cd /d "%ROOT%"
echo   - streaming
call "%ROOT%\mod\streaming\build.bat" > "%LOGS%\streaming.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: streaming. Last lines of build\merged_logs\streaming.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\streaming.log'" & goto :fail)
cd /d "%ROOT%"
echo   - fpsshader
call "%ROOT%\mod\fpsshader\build.bat" > "%LOGS%\fpsshader.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: fpsshader. Last lines of build\merged_logs\fpsshader.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\fpsshader.log'" & goto :fail)
cd /d "%ROOT%"
echo   - Nioh3EngineFix
call "%ROOT%\mod\Nioh3EngineFix\build.bat" > "%LOGS%\Nioh3EngineFix.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: Nioh3EngineFix. Last lines of build\merged_logs\Nioh3EngineFix.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\Nioh3EngineFix.log'" & goto :fail)
cd /d "%ROOT%"
echo   - soulcores
call "%ROOT%\mod\soulcores\build.bat" > "%LOGS%\soulcores.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: soulcores. Last lines of build\merged_logs\soulcores.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\soulcores.log'" & goto :fail)
cd /d "%ROOT%"
echo   - Nioh3BossRematch
call "%ROOT%\mod\Nioh3BossRematch\build.bat" > "%LOGS%\Nioh3BossRematch.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: Nioh3BossRematch. Last lines of build\merged_logs\Nioh3BossRematch.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\Nioh3BossRematch.log'" & goto :fail)
cd /d "%ROOT%"
echo   - tools\trips
call "%ROOT%\mod\tools\trips\build.bat" > "%LOGS%\tools_trips.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: tools\trips. Last lines of build\merged_logs\tools_trips.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\tools_trips.log'" & goto :fail)
cd /d "%ROOT%"
echo   - bossinsert
call "%ROOT%\mod\bossinsert\build.bat" > "%LOGS%\bossinsert.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: bossinsert. Last lines of build\merged_logs\bossinsert.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\bossinsert.log'" & goto :fail)
cd /d "%ROOT%"
echo   - enemyai
call "%ROOT%\mod\enemyai\build.bat" > "%LOGS%\enemyai.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: enemyai. Last lines of build\merged_logs\enemyai.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\enemyai.log'" & goto :fail)
cd /d "%ROOT%"
echo   - stylemeter
call "%ROOT%\mod\stylemeter\build.bat" > "%LOGS%\stylemeter.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: stylemeter. Last lines of build\merged_logs\stylemeter.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\stylemeter.log'" & goto :fail)
cd /d "%ROOT%"
echo   - framemeter
call "%ROOT%\mod\framemeter\build.bat" > "%LOGS%\framemeter.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: framemeter. Last lines of build\merged_logs\framemeter.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\framemeter.log'" & goto :fail)
cd /d "%ROOT%"
echo   - dpsmeter
call "%ROOT%\mod\dpsmeter\build.bat" > "%LOGS%\dpsmeter.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: dpsmeter. Last lines of build\merged_logs\dpsmeter.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\dpsmeter.log'" & goto :fail)
cd /d "%ROOT%"
echo   - extraweapons
call "%ROOT%\mod\extraweapons\build.bat" > "%LOGS%\extraweapons.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: extraweapons. Last lines of build\merged_logs\extraweapons.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\extraweapons.log'" & goto :fail)
cd /d "%ROOT%"
echo   - artsproficiency
call "%ROOT%\mod\artsproficiency\build.bat" > "%LOGS%\artsproficiency.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: artsproficiency. Last lines of build\merged_logs\artsproficiency.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\artsproficiency.log'" & goto :fail)
cd /d "%ROOT%"
echo   - tokoyamiwatch
call "%ROOT%\mod\tokoyamiwatch\build.bat" > "%LOGS%\tokoyamiwatch.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: tokoyamiwatch. Last lines of build\merged_logs\tokoyamiwatch.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\tokoyamiwatch.log'" & goto :fail)
cd /d "%ROOT%"
echo   - playerlog
call "%ROOT%\mod\playerlog\build.bat" > "%LOGS%\playerlog.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: playerlog. Last lines of build\merged_logs\playerlog.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\playerlog.log'" & goto :fail)
cd /d "%ROOT%"
echo   - Nioh3Training
call "%ROOT%\mod\Nioh3Training\build.bat" > "%LOGS%\Nioh3Training.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: Nioh3Training. Last lines of build\merged_logs\Nioh3Training.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\Nioh3Training.log'" & goto :fail)
cd /d "%ROOT%"
echo   - Nioh3CamKiProbe
call "%ROOT%\mod\Nioh3CamKiProbe\build.bat" > "%LOGS%\Nioh3CamKiProbe.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: Nioh3CamKiProbe. Last lines of build\merged_logs\Nioh3CamKiProbe.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\Nioh3CamKiProbe.log'" & goto :fail)
cd /d "%ROOT%"
echo   - jumpscare
call "%ROOT%\mod\jumpscare\build.bat" > "%LOGS%\jumpscare.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: jumpscare. Last lines of build\merged_logs\jumpscare.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\jumpscare.log'" & goto :fail)
cd /d "%ROOT%"
echo   - tools\bosses
call "%ROOT%\mod\tools\bosses\build.bat" > "%LOGS%\tools_bosses.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: tools\bosses. Last lines of build\merged_logs\tools_bosses.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\tools_bosses.log'" & goto :fail)
cd /d "%ROOT%"
echo   - tools\combat
call "%ROOT%\mod\tools\combat\build.bat" > "%LOGS%\tools_combat.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: tools\combat. Last lines of build\merged_logs\tools_combat.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\tools_combat.log'" & goto :fail)
cd /d "%ROOT%"
echo   - bossrush
call "%ROOT%\mod\bossrush\build.bat" > "%LOGS%\bossrush.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: bossrush. Last lines of build\merged_logs\bossrush.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\bossrush.log'" & goto :fail)
cd /d "%ROOT%"
echo   - tools\frames
call "%ROOT%\mod\tools\frames\build.bat" > "%LOGS%\tools_frames.log" 2>&1
if errorlevel 1 (cd /d "%ROOT%" & echo BUILD FAILED: tools\frames. Last lines of build\merged_logs\tools_frames.log: & powershell -NoProfile -Command "Get-Content -Tail 25 '%LOGS%\tools_frames.log'" & goto :fail)
cd /d "%ROOT%"
echo [3/5] Staging the install package
if exist "%PKG%" rmdir /s /q "%PKG%"
py -I release\stage_layout2.py --out "%PKG%" > "%LOGS%\stage.log" 2>&1 || (type "%LOGS%\stage.log" & goto :fail)
type "%LOGS%\stage.log"
rem HELD: Nioh3Training_action_records.tsv is not installed (the game root copy stays exactly as it is)
py -I "%~dp0build_install_merged_hold.py" "%PKG%" || goto :fail
echo [4/5] Installing into the game (saves + replaced files backed up under %LOCALAPPDATA%\KoeiTecmo\NIOH3-mod-backups)
tasklist /fi "imagename eq Nioh3.exe" | find /i "Nioh3.exe" >nul && (echo Nioh 3 was started. Not installed. & goto :fail)
py -I release\install_mod.py --package "%PKG%" --game-dir "%GAME%" || goto :fail
echo [5/5] Moving leftover files out of the game folder into Nioh3-Modding-Local\archive\game-root-2026-12-21
mkdir "%ARC%" 2>nul
mkdir "%ARC%\Mods" 2>nul
mkdir "%GAME%\Nioh3-Modding-Local\dumps" 2>nul
for %%f in ("%GAME%\Nioh3_RX_learned.lua") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3_RX_linkdata.lua") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3_snapshots.txt") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3BossRematch.asi.mod-off") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3BossRematch.log") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3BossRematch.log.old") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3BossRematch.skipped.txt") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3CamKiProbe.asi.mod-off") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3CamKiProbe.log") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3EngineFix-crash-*.txt") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3EngineFix.asi.stock-2026-12-04") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3EngineFix.skipped.txt") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3Run_LAST.txt") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3Training_actions.tsv") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3Training_grabs_learned.tsv") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3Training_ninja_dump.txt") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3Training_observe.tsv") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3Training_reactions_learned.tsv") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3Training.asi.*") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3Training.ini.stock-2026-12-04") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3Training.log") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3Training.old.log") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Nioh3Training.skipped.txt") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\install_mod.py") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\Install-Mod.cmd") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\install-mod.sh") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\INSTALL.txt") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\FIRST_TIME_INSTALL.md") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\SHA256SUMS.txt") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\update-linux.sh") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
for %%f in ("%GAME%\USER_GUIDE.md") do if exist "%%~ff" move /y "%%~ff" "%ARC%\" >nul
if exist "%GAME%\Nioh3_text_dump.bin" move /y "%GAME%\Nioh3_text_dump.bin" "%GAME%\Nioh3-Modding-Local\dumps\" >nul
if exist "%GAME%\Nioh3_v6B1FC343_image.bin" move /y "%GAME%\Nioh3_v6B1FC343_image.bin" "%GAME%\Nioh3-Modding-Local\dumps\" >nul
if exist "%GAME%\Nioh3_v6B1FC343_image.txt" move /y "%GAME%\Nioh3_v6B1FC343_image.txt" "%GAME%\Nioh3-Modding-Local\dumps\" >nul
if exist "%GAME%\Nioh3_v6B223E95_image.bin" move /y "%GAME%\Nioh3_v6B223E95_image.bin" "%GAME%\Nioh3-Modding-Local\dumps\" >nul
if exist "%GAME%\Nioh3_v6B223E95_image.txt" move /y "%GAME%\Nioh3_v6B223E95_image.txt" "%GAME%\Nioh3-Modding-Local\dumps\" >nul
if exist "%GAME%\Claude outputs\" move /y "%GAME%\Claude outputs" "%ARC%\Claude outputs" >nul
if exist "%GAME%\HayabusaClips\" move /y "%GAME%\HayabusaClips" "%ARC%\HayabusaClips" >nul
if exist "%GAME%\marks\" move /y "%GAME%\marks" "%ARC%\marks" >nul
if exist "%GAME%\Nioh3EngineFix_pj\" move /y "%GAME%\Nioh3EngineFix_pj" "%ARC%\Nioh3EngineFix_pj" >nul
if exist "%GAME%\Mods\Training\Nioh3Training.dll.pre-d152-2026-12-19" move /y "%GAME%\Mods\Training\Nioh3Training.dll.pre-d152-2026-12-19" "%ARC%\Mods\Mods_Training_Nioh3Training.dll.pre-d152-2026-12-19" >nul
if exist "%GAME%\Mods\Training\Nioh3Training.dll.pre-d153-2026-12-19" move /y "%GAME%\Mods\Training\Nioh3Training.dll.pre-d153-2026-12-19" "%ARC%\Mods\Mods_Training_Nioh3Training.dll.pre-d153-2026-12-19" >nul
if exist "%GAME%\Mods\Training\Nioh3Training.dll.pre-d154-2026-12-21" move /y "%GAME%\Mods\Training\Nioh3Training.dll.pre-d154-2026-12-21" "%ARC%\Mods\Mods_Training_Nioh3Training.dll.pre-d154-2026-12-21" >nul
if exist "%GAME%\Mods\Training\Nioh3Training_observe.tsv" move /y "%GAME%\Mods\Training\Nioh3Training_observe.tsv" "%ARC%\Mods\Mods_Training_Nioh3Training_observe.tsv" >nul
if exist "%GAME%\Mods\Jumpscare\Nioh3Training.log" move /y "%GAME%\Mods\Jumpscare\Nioh3Training.log" "%ARC%\Mods\Mods_Jumpscare_Nioh3Training.log" >nul
if exist "%GAME%\Mods\Weather\Nioh3Training.log" move /y "%GAME%\Mods\Weather\Nioh3Training.log" "%ARC%\Mods\Mods_Weather_Nioh3Training.log" >nul
if exist "%GAME%\package\archive_01.bin.bak" move /y "%GAME%\package\archive_01.bin.bak" "%ARC%\Mods\package_archive_01.bin.bak" >nul
if exist "%GAME%\package\archive_02.bin.pre-treetest-2026-12-15" move /y "%GAME%\package\archive_02.bin.pre-treetest-2026-12-15" "%ARC%\Mods\package_archive_02.bin.pre-treetest-2026-12-15" >nul
rem superseded notes / tools in Nioh3-Modding-Local (old layout or the d154 test kit; history only)
set "ML=%GAME%\Nioh3-Modding-Local"
mkdir "%ML%\archive\superseded_2026-12-21" 2>nul
mkdir "%ML%\archive\tree_re_2026-12-15" 2>nul
for %%f in (cleanup_d154.cmd TEST.md group-attack-turns-handoff.md ce_tables\Nioh3_Test_d154.ct ce_tables\Nioh3_Ninja_Survey.ct tools_ce\make_d154_ct.py tools_ce\make_test_ct.py tools_ce\make_ninja_ct.py tools_ce\ninja_survey_keys.tsv) do if exist "%ML%\%%f" move /y "%ML%\%%f" "%ML%\archive\superseded_2026-12-21\" >nul
if exist "%ML%\builds\" move /y "%ML%\builds" "%ML%\archive\superseded_2026-12-21\builds" >nul
if exist "%ML%\trees\" move /y "%ML%\trees" "%ML%\archive\tree_re_2026-12-15\trees" >nul
if exist "%ML%\tools\re\" move /y "%ML%\tools\re" "%ML%\archive\tree_re_2026-12-15\tools_re" >nul
if exist "%GAME%\Mods\DarkRealm\" rmdir "%GAME%\Mods\DarkRealm" 2>nul
if exist "%GAME%\Mods\PlayerLog\" rmdir "%GAME%\Mods\PlayerLog" 2>nul
if exist "%GAME%\Mods\TokoyamiWatch\" rmdir "%GAME%\Mods\TokoyamiWatch" 2>nul
echo.
echo DONE. Built, installed and tidied. Start the game and open the mod menu (F10).
goto :end
:fail
echo.
echo FAILED - see the message above. The game folder is unchanged unless step 4 already ran (its backups are listed above).
:end
pause
