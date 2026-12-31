#!/bin/bash
# The finished Linux program takes itself out of a made-up game, by clicks. Only the finished one shows it: it is one file that is moved while it
# runs, and .NET has unpacked its libraries into ~/.net. In a sandbox: no network, a home and a process list of its own, a virtual display.
#   tests/uninstall-finished.sh /path/to/Nioh3ModForge-Linux      needs Xvfb, xdotool, unshare
if [ -z "$UNINSTALL_INSIDE" ]; then
  [ -f "$1" ] || { sed -n 2,4p "$0"; exit 2; }
  for need in Xvfb xdotool unshare; do command -v $need > /dev/null || { echo "$need is missing"; exit 2; }; done
  UNINSTALL_INSIDE=$((100 + $$ % 30000)) exec unshare -rnm -p -f --mount-proc "$0" "$(readlink -f "$1")"
fi
box=$(mktemp -d) || exit 2
trap 'pkill Nioh3ModForge; pkill Xvfb; rm -rf "$box"' EXIT
# A display number of its own: /tmp is shared, and Xvfb takes the one of another sandbox for a leftover, because it does not see that process.
exec 3< <(exec Xvfb ":$UNINSTALL_INSIDE" -displayfd 1 -screen 0 1280x800x24 -nolisten tcp 2> /dev/null); read -r -t 10 n <&3 || exit 2
export DISPLAY=":$n"; bad=0
check() { if eval "$2"; then echo "PASS $1"; else echo "FAIL $1"; bad=1; fi; }
# With FORGE_SHOTS=folder: a picture after every click, named by its number and place. Needs import (ImageMagick).
clicks=0
shot() { [ -z "$FORGE_SHOTS" ] || import -window root "$FORGE_SHOTS/uninstall-$(printf %02d $clicks)$1.png" 2> /dev/null || true; }
click() { xdotool mousemove "$1" "$2" sleep .2 click 1 sleep 1.2; clicks=$((clicks + 1)); shot "-$1-$2"; }
until_true() { for _ in $(seq 50); do eval "$1" && return; sleep .2; done; }

for way in keep everything; do
  home=$box/$way/home game=$box/$way/Nioh3; engine=$game/Nioh3Engine; net=$home/.net; exe=$engine/Nioh3ModForge/Nioh3ModForge-Linux
  mkdir -p "$engine"/{Common,Nioh3ModForge} "$net"/{Nioh3ModForge-Linux/OLDER,Nioh3ModForge-Linux.new/UPDATE} "$box/$way/run"; chmod 700 "$box/$way/run"
  mkdir -p "$home/.config/nioh3-shrine"; echo '{"reportTipShown": true}' > "$home/.config/nioh3-shrine/forge-prefs.json"  # "How to report" would lie over the window
  [ $way = keep ] && mkdir -p "$net/OtherProgram" && echo theirs > "$net/OtherProgram/lib.so"
  printf MZ > "$game/Nioh3.exe"; echo core > "$engine/Common/Core.dll"; echo loader > "$game/Nioh3Engine.asi"; echo '[Mods]' > "$engine/Nioh3Engine.ini"; cp "$1" "$exe"; chmod +x "$exe"
  (cd / && exec env -i PATH=/usr/bin:/bin HOME="$home" XDG_RUNTIME_DIR="$box/$way/run" DISPLAY="$DISPLAY" N3_NO_REAL_SEND=1 "$exe") > "$box/said" 2>&1 & program=$!
  until_true "xdotool search --onlyvisible --name 'Nioh 3 Mod Forge' > /dev/null 2>&1"; sleep 2
  shot -opened
  check "$way: .NET unpacked its libraries" '[ "$(ls "$net/Nioh3ModForge-Linux" | wc -l)" = 2 ]'
  click 936 84; click 934 682                       # More > Uninstall...
  [ $way = everything ] && click 1000 222           # Remove everything of ours
  click 1172 156; click 812 510                     # Uninstall..., and yes
  check "$way: the mods are gone, the game is there" '[ ! -e "$exe" ] && [ ! -e "$game/Nioh3Engine.asi" ] && [ -f "$game/Nioh3.exe" ]'
  check "$way: the libraries stay while it runs" 'kill -0 $program && [ -d "$net/Nioh3ModForge-Linux" ]'
  click 1220 28                                     # closes the window
  until_true '! kill -0 $program 2> /dev/null'
  until_true '[ ! -d "$net/Nioh3ModForge-Linux" ]'; sleep .5
  check "$way: it has ended" '! kill -0 $program 2> /dev/null'
  check "$way: then its libraries go, also those of older versions and of an update" '[ ! -e "$net/Nioh3ModForge-Linux" ] && [ ! -e "$net/Nioh3ModForge-Linux.new" ]'
  if [ $way = keep ]; then check "keep: another program's stay, and the settings" '[ -f "$net/OtherProgram/lib.so" ] && [ -f "$engine/Nioh3Engine.ini" ]'
  else check "everything: no empty .net is left" '[ ! -e "$net" ]'; fi
  kill -0 $program 2> /dev/null && { cat "$box/said"; kill -9 $program; }
done
exit $bad
