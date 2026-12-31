#!/bin/bash
# The finished Linux program with the options of a shortcut, and what it leaves when it is ended from outside. In a sandbox: no network, a home and a
# process list of its own, a virtual display.
#   tests/start-finished.sh /path/to/Nioh3ModForge-Linux      needs Xvfb, xdotool, unshare, flock
if [ -z "$START_INSIDE" ]; then
  [ -f "$1" ] || { sed -n 2,4p "$0"; exit 2; }
  for need in Xvfb xdotool unshare flock; do command -v $need > /dev/null || { echo "$need is missing"; exit 2; }; done
  START_INSIDE=$((100 + $$ % 30000)) exec unshare -rnm -p -f --mount-proc "$0" "$(readlink -f "$1")"
fi
box=$(mktemp -d) || exit 2
trap 'pkill Nioh3ModForge; pkill Xvfb; rm -rf "$box"' EXIT
exec 3< <(exec Xvfb ":$START_INSIDE" -displayfd 1 -screen 0 1280x800x24 -nolisten tcp 2> /dev/null); read -r -t 10 n <&3 || exit 2
export DISPLAY=":$n"; bad=0
check() { if eval "$2"; then echo "PASS $1"; else echo "FAIL $1"; bad=1; fi; }
until_true() { for _ in $(seq 50); do eval "$1" && return; sleep .2; done; }

home=$box/home game=$box/Nioh3; exe=$box/Nioh3ModForge-Linux
mkdir -p "$home" "$game" "$box/run" "$box/temp"; chmod 700 "$box/run"; printf MZ > "$game/Nioh3.exe"; cp "$1" "$exe"; chmod +x "$exe"
start() { (cd "$box" && exec env -i PATH=/usr/bin:/bin HOME="$home" XDG_RUNTIME_DIR="$box/run" DISPLAY="$DISPLAY" TMPDIR="$box/temp" MESA_SHADER_CACHE_DISABLE=true N3_NO_REAL_SEND=1 "$exe" --root "$game" "$@"); }
# Without Mesa's cache: it looks for its folder in the real home, which is closed in here, and says so.
# A program in the temp folder gets no entry in the menu, so that is somewhere else here.
entry() { find "$home" -name '*.desktop' | grep -q .; }

start --tab tools --shot pictures/tools.png > "$box/said" 2>&1; code=$?
check "--shot ends by itself, without an error" '[ $code = 0 ] && [ ! -s "$box/said" ]'
[ ! -s "$box/said" ] || sed 's/^/  it said: /' "$box/said"
check "--shot made the picture" 'file "$box/pictures/tools.png" | grep -q "PNG image data"'
check "--shot made no entry in the menu of programs" '! entry'
start --tab settings --search camera --shot pictures/settings.png
check "another page is another picture" '[ -s "$box/pictures/settings.png" ] && ! cmp -s "$box/pictures/tools.png" "$box/pictures/settings.png"'
[ -n "$FORGE_SHOTS" ] && cp "$box"/pictures/*.png "$FORGE_SHOTS/"

start > "$box/said" 2>&1 & program=$!
until_true "xdotool search --onlyvisible --name 'Nioh 3 Mod Forge' > /dev/null 2>&1"; sleep 2
lock=$(find "$home" -name window-open)
check "a normal start makes the entry" entry
check "the open window is held" '[ -n "$lock" ] && ! flock -n -x "$lock" true'
pkill -9 Nioh3ModForge; wait $program 2> /dev/null
check "ended from outside, it is held no more" 'flock -n -x "$lock" true'
exit $bad
