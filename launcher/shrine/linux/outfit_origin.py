"""Which game an outfit was made for, and the headings of the outfit list (OutfitOrigin.cs; keep the marks and texts the same)."""
from __future__ import annotations

import os
from typing import Dict, List, Optional, Tuple

import forge_layout

KEPT_KIND = "nioh1-source"  # an outfit kept as it was downloaded; its files are in source/
KEPT_FOLDER = "source"
WHY_KEPT = "Kept as it came. Drop the download into Mod Forge for Windows again to convert it."
NIOH2_MARK = " (from Nioh 2, "
MAX_FILES, MAX_INIS, MAX_INI_BYTES = 20000, 2000, 1 << 20

# (game, heading, said while it has no outfit)
HEADINGS: List[Tuple[str, str, str]] = [
    ("nioh3", "Nioh 3", "None yet. Drop a Nioh 3 outfit here as downloaded."),
    ("nioh2", "Nioh 2", "None yet. Only Mod Forge for Windows can bring in Nioh 2 outfits so far."),
    ("nioh1", "Nioh 1", "None yet. Only Mod Forge for Windows can bring in Nioh 1 outfits so far."),
    ("", "Other", ""),
]

BOTH_GAMES = "commandlistn2general"  # Nioh 1 mods run the same command list, so the shaders of the player decide
NIOH2_SHADERS = ("c88c9263607f8622", "91ea5a0a0fc326fa", "2a34dafe51a2e514", "73278b6e442d3c47")
NIOH1_SHADERS = ("0b22ed4328eb2475", "1cd84404a5920e51", "59a6bf48f24d9968", "697cd7bb2e25754d", "6cbb8de3c9ed563f",
                 "a83e43ba16825c56", "d5c664038aa11c26", "ee01e9072281e3c6", "f7f8d2b4a2763e38")


def files_of(folder: str) -> List[str]:
    found: List[str] = []
    for here, dirs, names in os.walk(folder):
        dirs.sort()
        for n in sorted(names):
            p = os.path.join(here, n)
            if not os.path.islink(p):
                found.append(p)
            if len(found) > MAX_FILES:
                raise IOError("Too many files in this mod.")
    return found


def of_ini(text: str) -> str:
    text = text.lower()
    if any(s in text for s in NIOH2_SHADERS):
        return "nioh2"
    if any(s in text for s in NIOH1_SHADERS):
        return "nioh1"
    return "nioh2" if BOTH_GAMES in text else ""


def mesh_swap(names: List[str]) -> bool:
    """Only the names are looked at: a mesh swap .ini comes with .vb and .ib files."""
    ends = {os.path.splitext(n)[1].lower() for n in names}
    return {".ini", ".vb", ".ib"} <= ends


def of_mesh_swap_folder(folder: str) -> str:
    """"nioh1", "nioh2" or "" for an unpacked download."""
    files = files_of(folder)
    if not mesh_swap(files):
        return ""
    text = []
    for p in [f for f in files if f.lower().endswith(".ini")][:MAX_INIS]:
        off = any(part.lower().startswith("disabled") for part in os.path.relpath(p, folder).split(os.sep))
        if off or os.path.getsize(p) > MAX_INI_BYTES:
            continue
        with open(p, encoding="utf-8", errors="replace") as fh:
            text.append(fh.read())
    return of_ini("\n".join(text))


_known: Dict[tuple, bool] = {}


def fill(root: str, outfits: list) -> None:
    """Fills in the game where skin.json does not say it. Nioh 3 only when the game really has a file the outfit replaces."""
    import rdb_skins  # it imports this module
    ask = []
    for o in outfits:
        if o.game:
            continue
        if o.kind == KEPT_KIND:
            o.game = "nioh1"
        elif NIOH2_MARK in o.display_name:
            o.game = "nioh2"
        elif o.asset_hashes:
            ask.append(o)
    rdb = os.path.join(root, "package", "root.rdb")
    if not ask or not os.path.isfile(rdb):
        return
    try:
        at = (forge_layout.at(root, "package"), os.stat(rdb).st_mtime_ns)
        key = lambda o: at + (o.slug, len(o.asset_hashes), o.asset_hashes[0])
        new = [o for o in ask if key(o) not in _known]
        if new:
            has = rdb_skins.in_game(rdb, {h for o in new for h in o.asset_hashes})
            for o in new:
                _known[key(o)] = any(h in has for h in o.asset_hashes)
        for o in ask:
            if _known[key(o)]:
                o.game = "nioh3"
    except OSError:
        pass


def under_headings(outfits: list, with_empty: bool) -> List[Tuple[str, str, list]]:
    """(heading, said when it is empty, its outfits) in the order they had."""
    out = []
    for game, name, empty in HEADINGS:
        mine = [m for m in outfits if m.outfit_game == game]
        if mine or (with_empty and empty):
            out.append((name, empty, mine))
    return out


def why_off(kind: str) -> Optional[str]:
    return WHY_KEPT if kind == KEPT_KIND else None
