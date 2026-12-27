@echo off
rem Common loader Nioh3Engine.asi + Common/Core.dll (rewrite step 1, #162900, rebased #195379).
rem Source is mod/n3engine, not mod/Common: that path collides with mod/common on Windows.
call "%~dp0..\shared\link_check.bat" "%~dp0." || exit /b 1
setlocal
cd /d "%~dp0"
where cl >nul 2>nul && goto :have
if exist "%~dp0..\..\tools\msvc\setup_x64.bat" ( call "%~dp0..\..\tools\msvc\setup_x64.bat" & goto :have )
if exist "tools\msvc\setup_x64.bat" ( call "tools\msvc\setup_x64.bat" & goto :have )
echo ERROR: no MSVC toolchain found
exit /b 1
:have
if not exist build mkdir build
if not exist bin\Common mkdir bin\Common
set CF=/nologo /O2 /MT /EHsc /GS /W4 /WX /permissive- /std:c++17 /D_CRT_SECURE_NO_WARNINGS /Fobuild\
cl %CF% /Febuild\common_test.exe tests\common_test.cpp || exit /b 1
build\common_test.exe || exit /b 1
rem v3 live on/off: load kind, Core table versions (v2 callers keep a v2 table), [Mods] flag rules
cl %CF% /Febuild\liveflag_test.exe tests\liveflag_test.cpp || exit /b 1
build\liveflag_test.exe || exit /b 1
rem report #303: one Nioh3Engine.asi per process (mod/shared/single_instance_calc.h)
cl %CF% /Febuild\single_instance_test.exe tests\single_instance_test.cpp || exit /b 1
build\single_instance_test.exe || exit /b 1
rem Core v4 tools: service registry + refs, hook ownership ledger, tick order, fight context (tools/README-tools.md)
cl %CF% /Febuild\svc_test.exe tests\svc_test.cpp || exit /b 1
build\svc_test.exe || exit /b 1
rem Core's "modules" table: layout and privacy gate, as C and as C++
cl /nologo /O2 /MT /W4 /WX /std:c11 /Fobuild\ /Febuild\modules_abi_c.exe ..\shared\abi\tests\modules_abi_test.c || exit /b 1
build\modules_abi_c.exe || exit /b 1
cl %CF% /Febuild\modules_abi_cpp.exe ..\shared\abi\tests\modules_abi_test.cpp || exit /b 1
build\modules_abi_cpp.exe || exit /b 1
rem which faults of a loading module become a report
cl %CF% /Febuild\loadfault_test.exe tests\loadfault_test.cpp || exit /b 1
build\loadfault_test.exe || exit /b 1
cl %CF% /Febuild\manifest_test.exe tests\manifest_test.cpp || exit /b 1
build\manifest_test.exe || exit /b 1
rem report #304: Requires= parsing, the dependency rules, and every shipped manifest's Requires= names a real module
cl %CF% /Febuild\requires_test.exe tests\requires_test.cpp || exit /b 1
build\requires_test.exe || exit /b 1
where py >nul 2>nul && py -I tests\test_mod_requires.py ..\..\ || exit /b 1
where py >nul 2>nul && py -I tests\test_mod_order.py ..\..\ || exit /b 1
rem mod combos: Combo= parsing, the lit / dim / hidden rule, the built-in list, every shipped Combo= names a real module
cl %CF% /Febuild\combos_test.exe tests\combos_test.cpp || exit /b 1
build\combos_test.exe || exit /b 1
cl %CF% /Febuild\retired_test.exe tests\retired_test.cpp || exit /b 1
build\retired_test.exe || exit /b 1
where py >nul 2>nul && py -I tests\test_mod_combos.py ..\..\ || exit /b 1
rem TASK #197722: automatic Mods-menu tabs from other mods' ini/yaml (parser + byte-exact writes)
cl %CF% /UNDEBUG /Febuild\autocfg_test.exe ..\shared\tests\autocfg_test.cpp || exit /b 1
build\autocfg_test.exe || exit /b 1
rem install layouts (classic / Nioh3Engine\ folder / relocated Mods): one set of vectors for C++, Python and C#
cl %CF% /Febuild\engine_paths_test.exe ..\common\tests\engine_paths_test.cpp || exit /b 1
build\engine_paths_test.exe ..\..\release\tests\engine_layout_vectors.tsv || exit /b 1
cl %CF% /DNDEBUG /LD /Febin\Common\Core.dll src\core.cpp /link /PDB:build\Core.pdb /DEBUG:FULL /OPT:REF /OPT:ICF kernel32.lib || exit /b 1
cl %CF% /DNDEBUG /LD /Febin\Nioh3Engine.asi src\loader.cpp /link /PDB:build\Nioh3Engine.pdb /DEBUG:FULL /OPT:REF /OPT:ICF kernel32.lib version.lib || exit /b 1
rem offline smoke: fake game root with stub modules (BossRematch missing, CamKi on)
set SR=build\smoke
if exist %SR% rmdir /s /q %SR%
mkdir %SR%\Common
cl %CF% /LD /Febuild\stub_mod.dll tests\stub_mod.cpp /link kernel32.lib || exit /b 1
cl %CF% /Fe%SR%\loader_smoke.exe tests\loader_smoke.cpp kernel32.lib || exit /b 1
cl %CF% /LD /Febuild\stub_plugin.dll tests\stub_plugin.cpp /link kernel32.lib || exit /b 1
cl %CF% /LD /Febuild\stub_tool.dll tests\stub_tool.cpp /link kernel32.lib || exit /b 1
copy /y bin\Nioh3Engine.asi %SR%\ >nul & copy /y bin\Common\Core.dll %SR%\Common\ >nul
rem another program holds the log file: no line is lost, nobody waits long
%SR%\loader_smoke.exe busy || exit /b 1
%SR%\loader_smoke.exe stage build\stub_mod.dll || exit /b 1
(echo [Mods])> %SR%\Nioh3Engine.ini
%SR%\loader_smoke.exe || exit /b 1
rem the same loader and modules in a Nioh3Engine\ folder install, and with the Mods folder somewhere else
cl %CF% /Febuild\layout_smoke.exe tests\layout_smoke.cpp kernel32.lib || exit /b 1
build\layout_smoke.exe %SR% || exit /b 1
rem the shipped manifests give the load order and on / off states the loader had as a list in the code
%SR%\loader_smoke.exe order || exit /b 1
rem the same with a drop-in plugin on: the BeforeGame=1 mods are in front of it, Diagnostics and FramePacing still in front of Engine Fix
(echo [Mods])> %SR%\Nioh3Engine.ini
%SR%\loader_smoke.exe order build\stub_plugin.dll || exit /b 1
rmdir /s /q %SR%\plugins
(echo [Mods])> %SR%\Nioh3Engine.ini
rem made-up mods dropped into Mods\ and Performance\: loaded by their manifest alone (their Mods page rows: release/tests/test_mods_list.py)
%SR%\loader_smoke.exe drop build\stub_plugin.dll || exit /b 1
rmdir /s /q %SR%\Performance\DropPerf %SR%\Mods\DropMod %SR%\Mods\DropLive %SR%\Mods\DropOff %SR%\Mods\DropClean %SR%\Mods\DropNeeds %SR%\Mods\DropPlug %SR%\Mods\DropPlug2 %SR%\Mods\CombatFlow %SR%\Mods\ExtraWeapons
del /q %SR%\Mods\Weather\manifest.ini
(echo [Mods])> %SR%\Nioh3Engine.ini
rem a made-up pair of mods with one Combo= line and one N3ComboBind call: a row in Core's list and a live switch; the same with the Mod Combos
rem DLL if it is built
cl %CF% /LD /Febuild\stub_combo.dll tests\stub_combo.cpp /link kernel32.lib || exit /b 1
%SR%\loader_smoke.exe combos build\stub_combo.dll || exit /b 1
if exist ..\modcombos\build\Nioh3ModCombos.dll (%SR%\loader_smoke.exe combos build\stub_combo.dll ..\modcombos\build\Nioh3ModCombos.dll || exit /b 1)
for %%d in (PairA PairB) do rmdir /s /q %SR%\Mods\%%d
for %%f in (manifest.ini Nioh3ModCombos.ini ModCombos.dll) do if exist %SR%\Mods\ModCombos\%%f del /q %SR%\Mods\ModCombos\%%f
(echo [Mods])> %SR%\Nioh3Engine.ini
rem report #303: copies in scripts\ + update\ (game folder loaded first, then last): one active, two inert, both moved aside
%SR%\loader_smoke.exe dupe || exit /b 1
rmdir /s /q %SR%\Nioh3-old-asi-backup %SR%\update %SR%\scripts
%SR%\loader_smoke.exe dupe_rev || exit /b 1
rmdir /s /q %SR%\Nioh3-old-asi-backup %SR%\update %SR%\scripts
rem v2.0.4 (report #274): old copies in update\ / scripts\ are moved to a backup, then the next launch is clean
%SR%\loader_smoke.exe sub || exit /b 1
%SR%\loader_smoke.exe sub2 || exit /b 1
rmdir /s /q %SR%\Nioh3-old-asi-backup %SR%\update %SR%\scripts
rem report #326: root copies newer by file time but older by build stamp are moved too (a layout-1 set goes together)
%SR%\loader_smoke.exe stamp || exit /b 1
rmdir /s /q %SR%\Nioh3-old-asi-backup
rem file overlays (overlay.h): the list rules here; with a real ASI loader and a stand-in game: tests\overlay\build.bat, overlaytest.exe
cl %CF% /UNDEBUG /Febuild\overlay_list_test.exe tests\overlay_list_test.cpp || exit /b 1
build\overlay_list_test.exe || exit /b 1
rem TASK #197309: manifest mods (good, bad, duplicate, missing, off, built-in) load after the 20; then clean up for dbl
rem v3 live on/off: a meter with [Mods]=0 loads dormant, Weather=0 stays off; [Mods] flips reach the module's Nioh3Mod_SetEnabled
%SR%\loader_smoke.exe dormant || exit /b 1
(echo [Mods])> %SR%\Nioh3Engine.ini
rem rule 13: each module off once, every other one still loads (numbers past the end of the list do nothing)
for /l %%i in (0,1,99) do (%SR%\loader_smoke.exe off %%i || exit /b 1)
(echo [Mods])> %SR%\Nioh3Engine.ini
%SR%\loader_smoke.exe mf || exit /b 1
for %%d in (Zeta Alpha Beta Gamma Delta Eps FaultMod) do rmdir /s /q %SR%\Mods\%%d
del /q %SR%\Mods\StyleMeter\manifest.ini
(echo [Mods])> %SR%\Nioh3Engine.ini
rem Core v4 tools: Mods\Tools\<Name> (Tool=1) loads first and publishes; a Uses= mod loads; registry, refs, ledger, tick, ctx
copy /y build\stub_tool.dll %SR%\stub_tool.dll >nul
%SR%\loader_smoke.exe tools || exit /b 1
rmdir /s /q %SR%\Mods\Tools %SR%\Mods\Usery %SR%\Mods\Stubsvc
del /q %SR%\stub_tool.dll
(echo [Mods])> %SR%\Nioh3Engine.ini
rem modules that fault while they load, with the Reports tool (LoadFirst=1) and without it
cl %CF% /LD /Febuild\stub_fault.dll tests\stub_fault.cpp /link kernel32.lib || exit /b 1
for %%m in (reports none) do (
    %SR%\loader_smoke.exe faults build\stub_fault.dll %%m || exit /b 1
    rmdir /s /q %SR%\Mods\Tools %SR%\plugins
    for %%d in (DllFault DllProbe DllRefuse InitFault InitOver ZLast) do rmdir /s /q %SR%\Mods\%%d
)
rem a tool with Tell= that cannot run: the player gets one message box, unless he has switched off what it does
for %%m in (missing broken dllfault initfault refuse off fine silent) do (
    %SR%\loader_smoke.exe tell build\stub_fault.dll %%m || exit /b 1
    rmdir /s /q %SR%\Mods\Tools
)
rem the wait of those mods for the plugins, against a made-up Core (..\shared\plugins_wait.h)
%SR%\loader_smoke.exe pwait || exit /b 1
rem the game's main waits for the modules with BeforeGame=1 (src\startgate.h)
cl %CF% /LD /Febuild\stub_gate.dll tests\stub_gate.cpp /link kernel32.lib || exit /b 1
for %%c in (slow never loading off missing crash tool none plugins plugslow plugrefuse plugcrash order flip later laternone lateroff laterhost laterrefuse latercrash latermutex laterlimit delay delayplug delaylimit delaynowait delaynone delayjunk box boxplug lock nocall) do (
    (echo [Mods])> %SR%\Nioh3Engine.ini
    del /q %SR%\Nioh3Engine.log 2>nul
    %SR%\loader_smoke.exe gate build\stub_gate.dll %%c || exit /b 1
    if exist %SR%\dinput8.dll del /q %SR%\dinput8.dll
    if exist %SR%\plugins rmdir /s /q %SR%\plugins
    if exist %SR%\Mods\Tools rmdir /s /q %SR%\Mods\Tools
    for /d %%d in (%SR%\Mods\Gate*) do rmdir /s /q %%d
)
(echo [Mods])> %SR%\Nioh3Engine.ini
rem report #304: a mod loaded without what its manifest Requires= (or n3requires.h) names gets one WRN line
%SR%\loader_smoke.exe req || exit /b 1
rmdir /s /q %SR%\Mods\Needy
del /q %SR%\Mods\StyleMeter\manifest.ini
(echo [Mods])> %SR%\Nioh3Engine.ini
rem #163962 + #195988: leftover layout-1 root .asi files (only their presence matters) skip that module with one WRN
copy /y build\stub_mod.dll %SR%\Nioh3ColorFilters.asi >nul
copy /y build\stub_mod.dll %SR%\Nioh3Diagnostics.asi >nul
copy /y build\stub_mod.dll %SR%\Nioh3FramePacing.asi >nul
copy /y build\stub_mod.dll %SR%\Nioh3Streaming.asi >nul
copy /y build\stub_mod.dll %SR%\Nioh3FpsShaders.asi >nul
copy /y build\stub_mod.dll %SR%\Nioh3Training.asi >nul
copy /y build\stub_mod.dll %SR%\Nioh3StyleMeter.asi >nul
copy /y build\stub_mod.dll %SR%\Nioh3FrameMeter.asi >nul
copy /y build\stub_mod.dll %SR%\Nioh3CamKiProbe.asi >nul
%SR%\loader_smoke.exe dbl || exit /b 1
rem TASK #197602: NIOH3-Plugin-Loader plugins in plugins\ (kassent API v1) after the mods; then the same folder
rem with the real plugin loader present as dinput8.dll (it loads them, we must not)
for %%f in (Nioh3ColorFilters Nioh3Diagnostics Nioh3FramePacing Nioh3Streaming Nioh3FpsShaders Nioh3Training Nioh3StyleMeter Nioh3FrameMeter Nioh3CamKiProbe) do del /q %SR%\%%f.asi
mkdir %SR%\plugins %SR%\Mods\Kplug
for %%p in (APlug BCrash CRefuse DOff) do copy /y build\stub_plugin.dll %SR%\plugins\%%p.dll >nul
copy /y build\stub_plugin.dll %SR%\plugins\FOld.dll.shrine-off >nul
copy /y build\stub_mod.dll %SR%\plugins\ENoExport.dll >nul
copy /y build\stub_plugin.dll %SR%\Mods\Kplug\Kplug.dll >nul
(echo [Mod]) > %SR%\Mods\Kplug\manifest.ini
(echo Name=Kplug) >> %SR%\Mods\Kplug\manifest.ini
(echo Dll=Kplug.dll) >> %SR%\Mods\Kplug\manifest.ini
(echo [Plugins]) > %SR%\Nioh3Engine.ini
(echo DOff=0) >> %SR%\Nioh3Engine.ini
%SR%\loader_smoke.exe pl || exit /b 1
rmdir /s /q %SR%\Mods\Kplug
copy /y build\stub_plugin.dll %SR%\dinput8.dll >nul
%SR%\loader_smoke.exe plhost || exit /b 1
del /q %SR%\dinput8.dll
copy /y build\stub_plugin.dll %SR%\dinput8Proxy.asi >nul
%SR%\loader_smoke.exe plasi || exit /b 1
del /q %SR%\dinput8Proxy.asi
rmdir /s /q %SR%\plugins
rem odd situations: a locked, missing or half written ini, a read-only log, a mod that hangs or crashes in its Init, folder names in any
rem language, more than 64 mods, slips in a manifest, bad pointers from a mod
cl %CF% /LD /Febuild\stub_edge.dll tests\stub_edge.cpp /link kernel32.lib || exit /b 1
cl %CF% /Febuild\edge_smoke.exe tests\edge_smoke.cpp kernel32.lib || exit /b 1
if exist build\edge rmdir /s /q build\edge
build\edge_smoke.exe run all bin build\stub_edge.dll build\edge || exit /b 1
rmdir /s /q build\edge
echo built %~dp0bin\Nioh3Engine.asi + bin\Common\Core.dll
endlocal
