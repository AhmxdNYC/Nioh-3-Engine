#!/bin/sh
# Nioh 3 Mod Forge (Linux / SteamOS / Bazzite / Steam Deck / ROG Ally).
# Uses native Tk GUI when tkinter is installed and a display is active;
# automatically falls back to the zero-dependency built-in Local Web UI (stdlib only) on SteamOS/Bazzite!
here="$(cd "$(dirname "$0")" && pwd)"
if [ "${1:-}" = "--launch-game" ] || [ "${1:-}" = "--web" ]; then
    exec python3 "$here/shrine_web.py" "$@"
fi
if python3 -c "import tkinter" >/dev/null 2>&1 && [ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; then
    exec python3 "$here/shrine_tk.py" "$@"
fi
exec python3 "$here/shrine_web.py" "$@"
