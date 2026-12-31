#!/bin/sh
# The architecture window (docs/engineer/ARCH-TOOL.md). It ends when the window is closed.
exec python3 -I "$(dirname "$0")/arch.py" ui "$@"
