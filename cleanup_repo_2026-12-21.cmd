@echo off
rem 2026-12-21 cleanup (Claude): removes stale tracked backup files and the dead shotcap.h research hook, and keeps the game-derived shader assets out of git.
rem Run from anywhere; it works in the repo folder. Nothing is committed: review with git status, then commit yourself.
cd /d "%~dp0"
git rm -q --ignore-unmatch "mod/Nioh3Training/src/adds_data_gen.h.pre-yokaicap-2026-12-08" "mod/Nioh3Training/src/elite.h.pre-rngmix-2026-12-08" "mod/Nioh3Training/tools_ce/gen_adds_all.py.pre-yokaicap-2026-12-08" "mod/Nioh3Training/src/shotcap.h"
del /q "mod\Nioh3Training\src\adds_data_gen.h.pre-yokaicap-2026-12-08" "mod\Nioh3Training\src\elite.h.pre-rngmix-2026-12-08" "mod\Nioh3Training\tools_ce\gen_adds_all.py.pre-yokaicap-2026-12-08" "mod\Nioh3Training\src\shotcap.h" 2>nul
findstr /x /c:"mod/Nioh3EngineFix/assets/shader_dx12/*.file" ".git\info\exclude" >nul || echo mod/Nioh3EngineFix/assets/shader_dx12/*.file>> ".git\info\exclude"
if exist finish_arch_merge.cmd del /q finish_arch_merge.cmd
set "M=C:\Program Files (x86)\Steam\steamapps\common\Nioh3\Nioh3-Modding-Local"
if exist "%M%\archive\superseded_2026-12-21\Nioh3_SoundTest.lua" del /q "%M%\tools_ce\Nioh3_SoundTest.lua" 2>nul
git status --short
echo.
echo Done. Commit when ready. This file can be deleted afterwards.
pause
