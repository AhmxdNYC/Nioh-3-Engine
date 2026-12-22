#!/bin/sh
# Nioh 3 Mod Forge (Linux / SteamOS / Bazzite / Steam Deck / ROG Ally).
# Order, so players get a native window with nothing to install:
#   1. nioh3-mod-forge  - self-contained native build (Python + Tk bundled; built by
#                         .github/workflows/linux-forge-native.yml). Needs no python3, no python3-tk.
#   2. python3 + tkinter - shrine_tk.py, the same native window from source.
#   3. python3 only      - shrine_web.py in a native webview window (pywebview / GTK WebKit),
#                          else a Chromium-family browser in app mode, else the default browser (last resort).
# --web forces the web UI. Set NIOH3_FORGE_NO_NATIVE=1 to skip the bundled binary (debugging).
here="$(cd "$(dirname "$0")" && pwd)"
bin="$here/nioh3-mod-forge"

notify() {
    msg="$1"
    echo "Nioh 3 Mod Forge: $msg" >&2
    if command -v zenity >/dev/null 2>&1; then
        zenity --warning --title="Nioh 3 Mod Forge" --text="$msg" >/dev/null 2>&1 &
    elif command -v kdialog >/dev/null 2>&1; then
        kdialog --title "Nioh 3 Mod Forge" --sorry "$msg" >/dev/null 2>&1 &
    elif command -v notify-send >/dev/null 2>&1; then
        notify-send "Nioh 3 Mod Forge" "$msg" >/dev/null 2>&1 &
    fi
}

if [ "${1:-}" != "--web" ] && [ -f "$bin" ] && [ -z "${NIOH3_FORGE_NO_NATIVE:-}" ]; then
    [ -x "$bin" ] || chmod +x "$bin" 2>/dev/null
    "$bin" "$@"
    rc=$?
    # 126/127: cannot execute (wrong CPU, noexec mount); 255: bundle failed to start (e.g. glibc too old).
    case "$rc" in
        126|127|255) echo "Nioh 3 Mod Forge: native build could not start (exit $rc); using python3." >&2 ;;
        *) exit "$rc" ;;
    esac
fi

if ! command -v python3 >/dev/null 2>&1; then
    notify "Could not start: the bundled app did not run and python3 is not installed. Reinstall with Nioh3-Setup-Linux.pyz or report this on GitHub."
    exit 1
fi
if [ "${1:-}" = "--launch-game" ] || [ "${1:-}" = "--web" ]; then
    exec python3 "$here/shrine_web.py" "$@"
fi
selftest=0
for arg in "$@"; do
    case "$arg" in --selftest) selftest=1 ;; --) break ;; esac
done
# --selftest asks if the Tk window works: shrine_tk.py answers FAIL without tkinter, the web UI would open and never exit.
if [ "$selftest" = 1 ] || python3 -c "import tkinter" >/dev/null 2>&1; then
    exec python3 "$here/shrine_tk.py" "$@"   # falls back to shrine_web.py itself if Tk cannot open a window
fi
NIOH3_FORGE_FALLBACK_REASON="tkinter is not installed for python3"
export NIOH3_FORGE_FALLBACK_REASON
exec python3 "$here/shrine_web.py" "$@"
