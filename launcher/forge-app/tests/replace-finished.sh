#!/bin/bash
# Setup puts a newer Mod Forge over the one that is open, in a made-up game. Only the finished program shows it: it is one file, and what it had not
# used yet is read out of that file later. In a sandbox: no network, a home and a process list of its own, a virtual display.
#   tests/replace-finished.sh /path/to/older/Nioh3ModForge-Linux /path/to/newer/Nioh3ModForge-Linux      needs Xvfb, xdotool, unshare
# The older one has to be of 49d38c7e8 or later. As the first half of tests/finished_windows.py does it on Windows.
if [ -z "$REPLACE_INSIDE" ]; then
  [ -f "$1" ] && [ -f "$2" ] && ! cmp -s "$1" "$2" || { sed -n 2,5p "$0"; exit 2; }
  for need in Xvfb xdotool unshare python3; do command -v $need > /dev/null || { echo "$need is missing"; exit 2; }; done
  REPLACE_INSIDE=$((100 + $$ % 30000)) exec unshare -rnm -p -f --mount-proc "$0" "$(readlink -f "$1")" "$(readlink -f "$2")"
fi
root=$(cd "$(dirname "$0")/../../.." && pwd) || exit 2
box=$(mktemp -d) || exit 2
trap 'pkill Nioh3ModForge; pkill Xvfb; rm -rf "$box"' EXIT
# A display number of its own: /tmp is shared, and Xvfb takes the one of another sandbox for a leftover, because it does not see that process.
exec 3< <(exec Xvfb ":$REPLACE_INSIDE" -displayfd 1 -screen 0 1280x800x24 -nolisten tcp 2> /dev/null); read -r -t 10 n <&3 || exit 2
export DISPLAY=":$n"; bad=0
check() { if eval "$2"; then echo "PASS $1"; else echo "FAIL $1"; bad=1; fi; }
# With FORGE_SHOTS=folder: a picture after every click, named by its number and place. Needs import (ImageMagick).
clicks=0
shot() { [ -z "$FORGE_SHOTS" ] || import -window root "$FORGE_SHOTS/replace-$(printf %02d $clicks)$1.png" 2> /dev/null || true; }
click() { xdotool mousemove "$1" "$2" sleep .2 click 1 sleep 1.2; clicks=$((clicks + 1)); shot "-$1-$2"; }
until_true() { for _ in $(seq 75); do eval "$1" && return; sleep .2; done; false; }
hash() { sha256sum < "$1" | cut -c1-64; }
shown() { xdotool search --onlyvisible --name 'Nioh 3 Mod Forge' > /dev/null 2>&1; }
start() { (cd / && exec env -i PATH=/usr/bin:/bin HOME="$box/home" TMPDIR="$box/temp" XDG_RUNTIME_DIR="$box/run" DISPLAY="$DISPLAY" N3_NO_REAL_SEND=1 "$@" --demo) > "$box/said" 2>&1 & program=$!; }

mkdir -p "$box"/{home,temp,run,Nioh3/Nioh3Engine}; chmod 700 "$box/run"
engine=$box/Nioh3/Nioh3Engine; exe=$engine/Nioh3ModForge/Nioh3ModForge-Linux; older=$(hash "$1") newer=$(hash "$2")

# The archive of a release, and what Setup does with it (release/install_mod.py).
cat > "$box/setup.py" <<'PY'
import sys, tarfile
from pathlib import Path
root, what, archive, more = Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3]), sys.argv[4]
if what == "pack":
    with tarfile.open(archive, "w:gz", compresslevel=1) as tar:
        tar.add(more, "Nioh3-Mod-Forge-Linux/Nioh3ModForge-Linux")
        for name in ("shrine.sh", "shrine.desktop", "README.md"):
            tar.add(root / "release/forge-linux" / name, "Nioh3-Mod-Forge-Linux/linux/" + name)
else:
    sys.path.insert(0, str(root / "release"))
    import install_mod
    install_mod.extract_linux_mod_forge(archive, Path(more))
PY
setup() { python3 -I -B "$box/setup.py" "$root" "$@"; }
files() { (cd "$engine" && find . -type f | sort | tr '\n' ' '); }
setup pack "$box/older.tar.gz" "$1" & one=$!
setup pack "$box/newer.tar.gz" "$2" & wait $! && wait $one || exit 2
head -c 30000000 "$box/newer.tar.gz" > "$box/broken.tar.gz"
setup install "$box/older.tar.gz" "$engine" || exit 2
before=$(files)

start "$exe"; until_true shown; sleep 3
shot -opened
check "the older one is open" 'shown && [ "$(hash /proc/$program/exe)" = $older ]'
setup install "$box/broken.tar.gz" "$engine" 2> /dev/null
check "an archive that is cut off changes nothing" '[ "$(hash "$exe")" = $older ] && [ "$(files)" = "$before" ]'

# Whoever looks at the file meanwhile finds one of the two, whole.
(while [ ! -e "$box/done" ]; do hash "$exe"; done) > "$box/seen" & watcher=$!
setup install "$box/newer.tar.gz" "$engine"; took=$?
touch "$box/done"; wait $watcher
check "Setup puts the newer one in its place" '[ $took = 0 ] && [ "$(hash "$exe")" = $newer ] && [ -x "$exe" ]'
check "at no moment there is half a file" '[ -s "$box/seen" ] && ! grep -qvE "^($older|$newer)$" "$box/seen"'
check "nothing of the installation is left over" '[ "$(files)" = "$before" ]'

click 936 84; click 934 646                       # More > Report issue: needs parts of the program that nothing needed before
xdotool type "The camera turns."; click 450 546   # Attach logs: off until the player says yes
click 868 646                                     # Send: there is no network, so it is kept in the made-up game folder
until_true '[ -n "$(find "$box/temp" -name "report-*-modforge.zip")" ]'
check "the open one still writes a report, with its logs" 'kill -0 $program && [ -n "$(find "$box/temp" -name "report-*-modforge.json")" ] && [ -n "$(find "$box/temp" -name "report-*-modforge.zip")" ]'
click 1220 28                                     # closes the window
until_true '! kill -0 $program 2> /dev/null'
check "and it closes as always" '! kill -0 $program 2> /dev/null && wait $program'
[ $bad = 1 ] && cat "$box/said"
kill -9 $program 2> /dev/null

start sh "$engine/Nioh3ModForge/linux/shrine.sh"  # what the player's shortcut starts
until_true shown; sleep 1
check "the next start is the newer one" 'shown && [ "$(hash /proc/$program/exe)" = $newer ]'
click 1220 28; until_true '! kill -0 $program 2> /dev/null'
check "it closes too" '! kill -0 $program 2> /dev/null && wait $program'
exit $bad
