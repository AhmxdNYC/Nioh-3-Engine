#!/bin/bash
# Runs overlaytest.exe under every Proton found here (or only those whose folder name contains one of the arguments), each in a
# new prefix below this folder. The real display is not passed on, so no window can open. No Steam login, no internet, no game.
# Proton 11 and newer need a display: without one the first line a console program writes waits forever. They get Xvfb, which shows nothing.
#   ./run_proton.sh                    all
#   ./run_proton.sh "Proton 10" Experimental
cd "$(dirname "$(readlink -f "$0")")" || exit 2
steam=""
for d in "$HOME/.local/share/Steam" "$HOME/.steam/steam" "$HOME/.var/app/com.valvesoftware.Steam/.local/share/Steam"; do [ -d "$d/steamapps" ] && steam=$(readlink -f "$d") && break; done
[ -n "$steam" ] || { echo "FAIL no Steam folder found"; exit 2; }
libs=("$steam/steamapps/common")
while IFS= read -r p; do [ -d "$p/steamapps/common" ] && libs+=("$p/steamapps/common"); done < <(sed -n 's/.*"path"[[:space:]]*"\(.*\)".*/\1/p' "$steam/steamapps/libraryfolders.vdf" 2>/dev/null)
tools=()
for l in "${libs[@]}"; do for p in "$l"/Proton*/proton; do [ -f "$p" ] && tools+=("$(readlink -f "$p")"); done; done
for p in "$steam"/compatibilitytools.d/*/proton; do [ -f "$p" ] && tools+=("$(readlink -f "$p")"); done
mapfile -t tools < <(printf '%s\n' "${tools[@]}" | sort -u)
runtime() {  # the container a Proton asks for in its toolmanifest.vdf
  local id name; id=$(sed -n 's/.*"require_tool_appid"[[:space:]]*"\([0-9]*\)".*/\1/p' "$1/toolmanifest.vdf" 2>/dev/null)
  [ -n "$id" ] || return
  for l in "${libs[@]}"; do
    name=$(sed -n 's/.*"installdir"[[:space:]]*"\(.*\)".*/\1/p' "$l/../appmanifest_$id.acf" 2>/dev/null)
    [ -n "$name" ] && [ -x "$l/$name/_v2-entry-point" ] && { echo "$l/$name/_v2-entry-point"; return; }
  done
}
screen=(-u DISPLAY)
if command -v Xvfb > /dev/null; then
  exec 3< <(exec Xvfb -displayfd 1 -screen 0 1280x800x24 -nolisten tcp 2> /dev/null); xvfb=$!
  trap 'kill $xvfb 2> /dev/null' EXIT
  read -r -t 10 n <&3 && screen=(DISPLAY=":$n")
fi
[ "${screen[0]}" != -u ] || echo "no Xvfb here: Proton 11 and newer will not finish"
bad=0; ran=0; : > summary.txt
for p in "${tools[@]}"; do
  dir=$(dirname "$p"); name=$(basename "$dir")
  if [ $# -gt 0 ]; then hit=0; for a in "$@"; do [[ "$name" == *"$a"* ]] && hit=1; done; [ $hit = 1 ] || continue; fi
  safe=${name//[^A-Za-z0-9._-]/_}; pfx="$PWD/prefix-$safe"; rm -rf "$pfx" work results.txt; mkdir -p "$pfx"
  rt=$(runtime "$dir"); cmd=("$p" waitforexitandrun "$PWD/overlaytest.exe"); [ -n "$rt" ] && cmd=("$rt" --verb=waitforexitandrun -- "${cmd[@]}")
  echo "=== $name  (container: ${rt:-none})" | tee -a summary.txt
  env -u WAYLAND_DISPLAY "${screen[@]}" STEAM_COMPAT_DATA_PATH="$pfx" STEAM_COMPAT_CLIENT_INSTALL_PATH="$steam" STEAM_COMPAT_APP_ID=0 SteamAppId=0 SteamGameId=0 \
    WINEDLLOVERRIDES="dinput8=n,b" WINEDEBUG=-all OVL_PROTON="$name" N3_NO_REAL_SEND=1 timeout 1200 "${cmd[@]}" > "console-$safe.txt" 2>&1
  ran=$((ran+1))
  if grep -q '^DONE' results.txt 2>/dev/null; then tr -d '\r' < results.txt | tee "results-$safe.txt" >> summary.txt; tr -d '\r' < results.txt
  else echo "FAIL the test did not finish under $name, last lines of console-$safe.txt:" | tee -a summary.txt; tail -n 15 "console-$safe.txt" | tee -a summary.txt; fi
  grep -q '^DONE .* 0 failed' results.txt 2>/dev/null || bad=$((bad+1))
  rm -rf "$pfx"
done
echo "=== $ran Proton versions run, $bad with failures" | tee -a summary.txt
[ $ran -gt 0 ] && [ $bad = 0 ]
