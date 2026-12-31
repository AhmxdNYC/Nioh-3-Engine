#!/bin/sh
# Run from the Nioh 3 folder or its Nioh3Engine folder (or pass it). Turns the mod off. Does not touch saves or ini files.
# Same as "Restore Vanilla Game.cmd". "put-mod-back.sh" turns the mod back on.
# A test may set NIOH3_RESTORE_SKIP_RUNNING_CHECK=1. A normal run never does.
ROOT=${1:-$(dirname "$0")}
cd "$ROOT" 2>/dev/null || { echo "Folder not found: $ROOT"; exit 3; }
# 2.0.28: this file may lie in the Nioh3Engine folder; the game is then the folder above.
[ -f Nioh3.exe ] || [ ! -f ../Nioh3.exe ] || cd .. || exit 3
if [ ! -f Nioh3.exe ]; then
  echo "Put this file in the Nioh 3 folder, next to Nioh3.exe, or in its Nioh3Engine folder."
  echo "Nothing was changed."
  exit 3
fi
if [ "$NIOH3_RESTORE_SKIP_RUNNING_CHECK" != "1" ] && pgrep -if 'Nioh3\.exe' >/dev/null 2>&1; then
  echo "Close Nioh 3 first. Nothing was changed. Saves were not touched."
  exit 2
fi
if [ "$2" != "--yes" ]; then
  echo "This turns the mod off so Nioh 3 starts as the normal game."
  echo "Game shader files the mod changed go back to the game's own files."
  echo "Saves, ini settings, the updater, and the website shortcut stay."
  printf "Turn the mod off now? y or n: "
  read -r answer
  case "$answer" in y|Y|yes|YES) ;; *) echo "Cancelled. Nothing was changed."; exit 0;; esac
fi
moved=0
for f in dinput8.dll Nioh3Engine.asi Nioh3EngineFix.asi Nioh3BossRematch.asi Nioh3Training.asi Nioh3CamKiProbe.asi; do
  [ -e "$f" ] || continue
  if [ -e "$f.mod-off" ]; then echo "Left $f in place because $f.mod-off is already there."; exit 1; fi
  mv "$f" "$f.mod-off" || { echo "Could not rename $f. Close the game and try again."; exit 1; }
  moved=1
done
# Shader files the mod swapped in shader_dx12. The table lists: name, the game's sha256, the mod's sha256.
# The game's original is kept in Nioh3Mod_shader_dx12/original. Only a file that is exactly the mod's
# version is replaced, and only by an original that is exactly the game's version.
hash() { [ -f "$1" ] || return 0; if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }
CR=$(printf '\r')
for SD in Nioh3Mod_shader_dx12 Nioh3Engine/Nioh3Mod_shader_dx12; do
  if [ -f "$SD/shaders.txt" ]; then
    left=0
    while read -r name base ours _; do
      case "$name" in ''|'#'*) continue;; esac
      ours=${ours%"$CR"}; hex=${name#0x}; hex=${hex%.file}
      case "$name:$hex" in 0x*.file:?*) ;; *) echo "Stopped: shaders.txt has a bad file name: $name"; exit 1;; esac
      case "$hex" in *[!0-9a-fA-F]*) echo "Stopped: shaders.txt has a bad file name: $name"; exit 1;; esac
      [ -f "$SD/original/$name" ] || continue
      if [ "$(hash "$SD/original/$name")" != "$base" ]; then
        echo "Stopped: the saved original of shader_dx12/$name is damaged. The game file was not changed."
        echo "Use Steam \"Verify integrity of game files\" to get the game's own file back."
        exit 1
      fi
      now=$(hash "shader_dx12/$name")
      if [ "$now" = "$base" ]; then rm -f "$SD/original/$name"; continue; fi
      if [ "$now" != "$ours" ]; then
        echo "Left shader_dx12/$name as it is: it is not the mod's file (a game update may have changed it)."
        left=1; continue
      fi
      tmp="shader_dx12/$name.nioh3-restore"
      if ! cp "$SD/original/$name" "$tmp" || [ "$(hash "$tmp")" != "$base" ] || ! mv -f "$tmp" "shader_dx12/$name"; then
        rm -f "$tmp"; echo "Could not put shader_dx12/$name back. Close the game and try again."; exit 1
      fi
      rm -f "$SD/original/$name"
      echo "Put the game's own shader_dx12/$name back."
      moved=1
    done < "$SD/shaders.txt"
    if [ "$left" = 0 ]; then rm -f "$SD/shaders.txt"; rmdir "$SD/original" 2>/dev/null; rmdir "$SD" 2>/dev/null; fi
  fi
done
if [ "$moved" = 0 ]; then
  echo "The mod is already off. Run put-mod-back.sh to turn it on."
  exit 0
fi
echo "The mod is off. Start Nioh 3 from Steam for the normal game."
echo "You can also remove WINEDLLOVERRIDES=\"dinput8=n,b\" from the Steam launch options."
echo "Saves were not touched. Run put-mod-back.sh to turn the mod on again."
exit 0
