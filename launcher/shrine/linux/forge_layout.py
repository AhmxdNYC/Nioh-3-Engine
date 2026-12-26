"""Where our files live, for the Linux Mod Forge (same rules as launcher/forge-core/EngineLayout.cs, detection in engine_layout.py).

Mod Forge keeps talking about "Mods/X/X.dll" or "shrine-names.json" below the game folder in the classic and the tidy layout
(names in profiles, rules and logs stay the same): at() turns such a name into the real path, rel() a real path into the name.
"""
import os
import re
import sys

import mod_catalog

try:
    import engine_layout  # shipped beside this file
except ImportError:       # source tree: the one copy is release/engine_layout.py
    sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "release"))
    import engine_layout

FOLDER = engine_layout.FOLDER
# Our own names start with one of these and end there or go on with . _ -: every module's file name (mod_catalog) and the rest here.
OTHER_STEMS = (
    "Nioh3Engine", "Nioh3ModForge", "Nioh3Updater", "Nioh3ModEvents", "Nioh3CrashReports", "Nioh3Reports",
    "Nioh3FightRecorder", "Nioh3Mod", "Nioh3-Mod-Forge", "Nioh3-old-asi-backup", "Nioh3-Emergency-Report", "nioh3-update", "SaveSlots",
)
STEMS = tuple(m.dll.rsplit(".", 1)[0] for m in mod_catalog.SHIPPED) + tuple("Nioh3" + old for old in mod_catalog.REPLACED) + OTHER_STEMS
_OWN = re.compile(r"(?:(?:" + "|".join(map(re.escape, STEMS)) + r")(?=$|[._-])|\.?shrine-|\.nioh3-|\.forge-|Nioh3 Mod Website\.url$"
                  r"|Restore Vanilla Game\.cmd$|Put the mod back\.cmd$|restore-vanilla\.sh$|put-mod-back\.sh$|update-linux\.sh$|catalog\.json$)", re.I)
# Loaders and .asi mods stay beside Nioh3.exe, switched off or not: that is where the ASI loader looks.
_GAME_SIDE = re.compile(r".*\.(?:asi|addon|addon64)(?:\..*)?$|dinput8\.dll", re.I)
_GROUPS = ("performance", "common", "ui")


def of(root):
    return engine_layout.detect(root)


def _place(lay, first, alone):
    """(folder, name) that holds the top-level name `first` of the game folder; alone = nothing below it is asked for."""
    if lay.tidy:
        low = first.lower()
        if low == "mods":
            return os.path.split(str(lay.mods))
        if low in _GROUPS or (low != FOLDER.lower() and _OWN.match(first) and not (alone and _GAME_SIDE.match(first))):
            return str(lay.engine), first
    return str(lay.game), first


def place(directory, name):
    """For a look-up by name in `directory`: where to look instead when it is a game folder with the tidy layout."""
    if not os.path.isdir(os.path.join(directory, FOLDER)):
        return directory, name
    return _place(of(directory), name, True)


def top(root, first, alone):
    """(folder, name) that holds a top-level file (alone) or folder of the game folder."""
    return _place(of(root), first, alone)


def at(root, *parts):
    names = [n for p in parts for n in p.replace("\\", "/").split("/") if n]
    if not names:
        return str(root)
    return os.path.join(*top(root, names[0], len(names) == 1), *names[1:])


def _below(folder, path):
    """path below folder with the folder's part cut off; None = not in it, "" = the folder itself."""
    base = os.path.abspath(str(folder)).rstrip("\\/")
    full = os.path.abspath(path)
    if os.path.normcase(full) == os.path.normcase(base):
        return ""
    return full[len(base) + 1:] if os.path.normcase(full).startswith(os.path.normcase(base) + os.sep) else None


def rel(root, path):
    """A real path -> its name below the game folder ("." = a top folder itself), None when it is in none of our places."""
    lay = of(root)
    if lay.tidy:
        got = _below(lay.mods, path)
        if got is not None:
            return os.path.join("Mods", got) if got else "Mods"
        got = _below(lay.engine, path)
        if got is not None:
            return got or "."
    got = _below(root, path)
    return None if got is None else got or "."


def inside(root, path):
    """Below the game folder or below the Mods folder that belongs to it, links resolved."""
    full = os.path.realpath(path)
    return any(_below(os.path.realpath(str(d)), full) is not None for d in (root, of(root).mods))


def roots(root):
    """Folders whose files belong to the game folder's top level: the game folder, and Nioh3Engine in tidy."""
    lay = of(root)
    return [str(root), str(lay.engine)] if lay.tidy else [str(root)]


def walk(root):
    """os.walk over the game folder, then over a Mods folder that lies elsewhere."""
    yield from os.walk(root)
    mods = str(of(root).mods)
    if _below(root, mods) is None and not os.path.islink(mods):
        yield from os.walk(mods)


def find_game(start):
    """The game folder when `start` is it, or is the Nioh3Engine folder in it; else None."""
    got = engine_layout.find_game(os.path.abspath(start)) if start else None
    return str(got) if got else None


def own_game_dirs():
    """The game folder this Mod Forge lies in (<game>/Nioh3Engine/Nioh3ModForge/linux, or <game>/Nioh3ModForge/linux)."""
    here = os.path.dirname(os.path.realpath(sys.executable if getattr(sys, "frozen", False) else __file__))
    for _ in range(4):
        got = find_game(here)
        if got:
            return [got]
        here = os.path.dirname(here)
    return []
