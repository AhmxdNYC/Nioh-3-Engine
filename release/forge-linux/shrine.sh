#!/bin/sh
# Starts Nioh 3 Mod Forge. Players' shortcuts and Steam launch options name this file, so it stays.
self="$(readlink -f "$0" 2>/dev/null)"  # also when it is started through a link
[ -n "$self" ] || self="$0"
here="$(cd "$(dirname "$self")" && pwd)"
app="$here/../Nioh3ModForge-Linux"
[ -x "$app" ] || chmod +x "$app" 2>/dev/null

if [ "${1:-}" = "--launch-game" ]; then
    # Steam: sh shrine.sh --launch-game -- %command%. Launch options made with an earlier version may not have the "--".
    shift
    case "${1:-}" in -*) ;; *) set -- -- "$@" ;; esac
    # The game starts also when Mod Forge breaks before it started it. The exit code cannot tell that, because a game that crashed ends
    # with the same ones. So Mod Forge removes this file once the game runs or its window is open (LaunchGuard.StopWaiting).
    waiting="$(mktemp "${XDG_RUNTIME_DIR:-/tmp}/nioh3-forge.XXXXXX" 2>/dev/null || mktemp "/tmp/nioh3-forge.XXXXXX" 2>/dev/null)"
    N3_FORGE_WAITING="$waiting" "$app" --launch-game "$@"
    code=$?
    broke=no
    if [ -n "$waiting" ] && [ -e "$waiting" ]; then
        rm -f "$waiting"
        # 0: it did what it was asked. 130, 143: it was told to end (Stop in Steam).
        case "$code" in 0|130|143) ;; *) broke=yes ;; esac
    elif [ -z "$waiting" ]; then
        case "$code" in 126|127) broke=yes ;; esac  # no file could be made: only when it surely never ran
    fi
    if [ "$broke" = yes ]; then
        while [ $# -gt 0 ] && [ "$1" != "--" ]; do shift; done
        if [ $# -gt 1 ]; then
            shift
            echo "Mod Forge did not work (exit code $code). The game is started without it." >&2
            exec "$@"
        fi
    fi
    exit "$code"
fi

if [ -x "$app" ]; then exec "$app" "$@"; fi
text="Mod Forge is not complete: Nioh3ModForge-Linux is missing or may not be started. Run Nioh3-Setup-Linux.pyz again."
echo "$text" >&2
if command -v zenity >/dev/null 2>&1; then zenity --warning --title="Nioh 3 Mod Forge" --text="$text" >/dev/null 2>&1
elif command -v kdialog >/dev/null 2>&1; then kdialog --title "Nioh 3 Mod Forge" --sorry "$text" >/dev/null 2>&1
elif command -v notify-send >/dev/null 2>&1; then notify-send "Nioh 3 Mod Forge" "$text" >/dev/null 2>&1
fi
exit 1
