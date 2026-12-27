#!/bin/sh
# Build the self-contained native Linux Mod Forge: one ELF with Python, Tk (and tkdnd drag and drop) bundled,
# so players need no python3-tk. Run on Linux x86_64 with an old-enough glibc (CI: ubuntu-22.04, glibc 2.35).
#   python3 -m pip install pyinstaller tkinterdnd2   (python3 must have a working tkinter)
#   sh build_native.sh [OUT_DIR]  ->  OUT_DIR/nioh3-mod-forge (default ./dist)
# Shipped as Nioh3ModForge/linux/nioh3-mod-forge; shrine.sh runs it first. rules.json / catalog.json are read
# from Nioh3ModForge/ beside it when present (bundled copies are the fallback).
set -eu
here="$(cd "$(dirname "$0")" && pwd)"
shrine="$(dirname "$here")"
out="${1:-$here/dist}"
engine_layout="$here/../../../release"  # engine_layout.py lives there in the source tree, beside this script in the tarball
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
python3 -c "import tkinter; tkinter.Tcl()" || { echo "build python3 has no working tkinter" >&2; exit 1; }
dnd=""
if python3 -c "import tkinterdnd2" >/dev/null 2>&1; then dnd="--collect-all tkinterdnd2"; fi
# what we ship (names, folders, first texts) comes from the mods' manifests, at every build
python3 -I "$here/../../../release/gen_modules.py" --forge-py "$work/gen/shipped_mods.py"
# shellcheck disable=SC2086
python3 -m PyInstaller --noconfirm --clean --onefile --name nioh3-mod-forge \
    --distpath "$out" --workpath "$work/build" --specpath "$work" \
    --paths "$here" --paths "$engine_layout" --paths "$work/gen" \
    --hidden-import shrine_web --hidden-import shrine_settings --hidden-import shrine_keybinds \
    --hidden-import rdb_skins --hidden-import outfit_origin --hidden-import trial_files --hidden-import forge_layout --hidden-import mod_catalog --hidden-import shipped_mods --hidden-import engine_layout --hidden-import shrine_report --hidden-import report_index --hidden-import area_rules --hidden-import shrine_launch --hidden-import tkinter.filedialog --hidden-import tkinter.font \
    --add-data "$shrine/rules.json:." --add-data "$here/../../../mod/settings/catalog.json:." \
    $dnd "$here/shrine_tk.py"
echo "built $out/nioh3-mod-forge"
