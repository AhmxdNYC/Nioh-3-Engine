@echo off
setlocal EnableExtensions
rem Double-click in the Nioh 3 folder or its Nioh3Engine folder. Turns the mod off. Does not touch saves or ini files.
rem A test may set NIOH3_RESTORE_SKIP_RUNNING_CHECK=1. A double-click never does.
if not "%~1"=="" (pushd "%~1" || exit /b 3) else (pushd "%~dp0" || exit /b 3)
set "ROOT=%CD%"
popd
set ROOT=%ROOT%\
rem 2.0.28: this file may lie in the Nioh3Engine folder; the game is then the folder above.
if not exist "%ROOT%Nioh3.exe" if exist "%ROOT%..\Nioh3.exe" for %%I in ("%ROOT%..") do set "ROOT=%%~fI\"

if not exist "%ROOT%Nioh3.exe" (
  echo Put this file in the Nioh 3 folder, next to Nioh3.exe, or in its Nioh3Engine folder.
  echo Nothing was changed.
  if not "%~2"=="--yes" pause
  exit /b 3
)

if not "%NIOH3_RESTORE_SKIP_RUNNING_CHECK%"=="1" (
  tasklist /FI "IMAGENAME eq Nioh3.exe" /FO CSV /NH 2>nul | findstr /I /C:"Nioh3.exe" >nul
  if not errorlevel 1 (
    echo Close Nioh 3 first. Nothing was changed. Saves were not touched.
    if not "%~2"=="--yes" pause
    exit /b 2
  )
)

if /I not "%~2"=="--yes" (
  echo This turns the mod off so Nioh 3 starts as the normal game.
  echo Game shader files the mod changed go back to the game's own files.
  echo Saves, ini settings, the updater, and the website shortcut stay.
  echo.
  choice /C YN /N /M "Turn the mod off now? Y or N: "
  if errorlevel 2 (
    echo Cancelled. Nothing was changed.
    exit /b 0
  )
)

set "MOVED=0"
call :park dinput8.dll
if errorlevel 1 exit /b 1
rem Layout 2 (rewrite): the one loader .asi; the module DLLs in Mods\ and Performance\ load only through it.
call :park Nioh3Engine.asi
if errorlevel 1 exit /b 1
call :park Nioh3EngineFix.asi
if errorlevel 1 exit /b 1
call :park Nioh3BossRematch.asi
if errorlevel 1 exit /b 1
call :park Nioh3Training.asi
if errorlevel 1 exit /b 1
call :park Nioh3CamKiProbe.asi
if errorlevel 1 exit /b 1
call :shaders "%ROOT%Nioh3Mod_shader_dx12\"
if errorlevel 1 exit /b 1
call :shaders "%ROOT%Nioh3Engine\Nioh3Mod_shader_dx12\"
if errorlevel 1 exit /b 1
if "%MOVED%"=="0" (
  echo The mod is already off. Double-click "Put the mod back.cmd" to turn it on.
  if not "%~2"=="--yes" pause
  exit /b 0
)
echo The mod is off. Start Nioh 3 from Steam for the normal game.
echo Saves were not touched. Double-click "Put the mod back.cmd" to turn the mod on again.
if not "%~2"=="--yes" pause
exit /b 0

:park
if not exist "%ROOT%%~1" exit /b 0
if exist "%ROOT%%~1.mod-off" (
  echo Left %~1 in place because %~1.mod-off is already there.
  exit /b 1
)
ren "%ROOT%%~1" "%~1.mod-off"
if errorlevel 1 (
  echo Could not rename %~1. Close the game and try again.
  exit /b 1
)
set "MOVED=1"
exit /b 0

rem Shader files the mod swapped in shader_dx12. The table lists: name, the game's sha256, the mod's sha256.
rem The game's original is kept in Nioh3Mod_shader_dx12\original (in the game folder or in Nioh3Engine). Only a file that is exactly the mod's
rem version is replaced, and only by an original that is exactly the game's version.
:shaders
set "SD=%~1"
set "SHADER_LEFT=0"
if not exist "%SD%shaders.txt" exit /b 0
for /f "usebackq eol=# tokens=1-3" %%a in ("%SD%shaders.txt") do (
  call :unshade %%a %%b %%c
  if errorlevel 1 exit /b 1
)
if "%SHADER_LEFT%"=="1" exit /b 0
del "%SD%shaders.txt"
rd "%SD%original" 2>nul
rd "%SD%" 2>nul
exit /b 0

:unshade
set "NAME=%~1"
set "BASE=%~2"
set "OURS=%~3"
echo(%NAME%| findstr /R /I /X "0x[0-9a-f]*\.file" >nul
if errorlevel 1 goto :unshade_bad
if not exist "%SD%original\%NAME%" exit /b 0
call :hash "%SD%original\%NAME%"
if /I not "%HASH%"=="%BASE%" goto :unshade_damaged
call :hash "%ROOT%shader_dx12\%NAME%"
if /I "%HASH%"=="%BASE%" goto :unshade_drop
if /I not "%HASH%"=="%OURS%" goto :unshade_unknown
copy /b /y "%SD%original\%NAME%" "%ROOT%shader_dx12\%NAME%.nioh3-restore" >nul || goto :unshade_fail
call :hash "%ROOT%shader_dx12\%NAME%.nioh3-restore"
if /I not "%HASH%"=="%BASE%" goto :unshade_fail
move /y "%ROOT%shader_dx12\%NAME%.nioh3-restore" "%ROOT%shader_dx12\%NAME%" >nul || goto :unshade_fail
set "MOVED=1"
echo Put the game's own shader_dx12\%NAME% back.
:unshade_drop
del "%SD%original\%NAME%"
exit /b 0
:unshade_unknown
echo Left shader_dx12\%NAME% as it is: it is not the mod's file (a game update may have changed it).
set "SHADER_LEFT=1"
exit /b 0
:unshade_bad
echo Stopped: shaders.txt has a bad file name: %NAME%
exit /b 1
:unshade_damaged
echo Stopped: the saved original of shader_dx12\%NAME% is damaged. The game file was not changed.
echo Use Steam "Verify integrity of game files" to get the game's own file back.
exit /b 1
:unshade_fail
if exist "%ROOT%shader_dx12\%NAME%.nioh3-restore" del "%ROOT%shader_dx12\%NAME%.nioh3-restore"
echo Could not put shader_dx12\%NAME% back. Close the game and try again.
exit /b 1

:hash
set "HASH="
if not exist "%~1" exit /b 0
rem certutil prints a title line, then the hash (older Windows puts spaces in it), then a status line.
for /f "skip=1 delims=" %%h in ('certutil -hashfile "%~1" SHA256') do if not defined HASH set "HASH=%%h"
if defined HASH set "HASH=%HASH: =%"
exit /b 0
