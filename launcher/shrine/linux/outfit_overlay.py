"""Where outfit mods go: Mods/Outfits/overlay/. The game's own package/ and archive/ are only read.

Twin of launcher/shrine/OutfitOverlay.cs and OldBake.cs; the list format is mod/shared/overlay_list_calc.h. Nioh3Engine.asi reads
overlay.txt at game start and lets the ASI loader hand the game these files.
"""
from __future__ import annotations

import hashlib
import json
import os
import re
import shutil
import struct
import uuid
import zlib
from typing import Callable, Dict, List, Optional, Set, Tuple

import forge_layout
import mod_catalog

LIST, STATUS, STATE = "overlay.txt", "overlay-status.txt", "outfits.json"
PACKAGE, MASKS = "package", "masks"
LOADER_MAJOR = 10  # the first Ultimate ASI Loader that also lists files which exist only in the overlay
OLD_STATE, ORIG = "shrine-rdb-state.json", ".shrine-orig"
CRC_MAX = 64 << 20
_EPOCH = 116444736000000000
_HELP = " Nothing was changed. In Steam: Nioh 3, Properties, Installed Files, Verify integrity. Then open Mod Forge again."


def directory(root: str) -> str:
    return forge_layout.at(root, *mod_catalog.OUTFITS.dir.split("/"), "overlay")


def file_of(root: str, rel: str) -> str:
    return os.path.join(directory(root), *rel.split("\\"))


def _game(root: str, rel: str) -> str:
    return os.path.join(root, *rel.split("\\"))


def write(root: str, rel: str, data: bytes) -> None:
    path = file_of(root, rel)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    if os.path.islink(path):
        raise IOError(f"{rel} in the outfit overlay is a link.")
    _atomic(path, data)


def _atomic(path: str, data: bytes) -> None:
    tmp = f"{path}.shrine-tmp-{uuid.uuid4().hex}"
    try:
        with open(tmp, "wb") as fh:
            fh.write(data)
            fh.flush()
            os.fsync(fh.fileno())
        os.replace(tmp, path)
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)


def crc32(path: str) -> str:
    c = 0
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            c = zlib.crc32(chunk, c)
    return f"{c:08x}"


def base_of(root: str, rel: str) -> List[str]:
    path = _game(root, rel)
    st = os.stat(path)
    return ["base", rel, str(st.st_size), str(_EPOCH + st.st_mtime_ns // 100), crc32(path) if st.st_size <= CRC_MAX else "-"]


def count_of(root: str, pattern: str) -> int:
    folder, mask = pattern.rsplit("\\", 1)
    rx = re.compile(re.escape(mask).replace(r"\*", ".*") + "$", re.IGNORECASE)
    path = _game(root, folder)
    return sum(1 for e in os.scandir(path) if e.is_file() and rx.match(e.name)) if os.path.isdir(path) else 0


# groups: name -> its base / count / file lines, split at the tabs
Groups = Dict[str, List[List[str]]]


def read(root: str) -> Optional[Groups]:
    """None when there is no list, or not a whole one of ours."""
    try:
        with open(file_of(root, LIST), encoding="utf-8") as fh:
            lines = [ln.rstrip("\r") for ln in fh.read().split("\n") if ln.strip("\r")]
    except (OSError, UnicodeDecodeError):
        return None
    if len(lines) < 2 or lines[0] != "N3OVERLAY\t1" or lines[-1] != "end":
        return None
    out: Groups = {}
    name = None
    for ln in lines[1:-1]:
        f = ln.split("\t")
        if f[0] == "group" and len(f) == 2:
            name = f[1]
            out[name] = []
        elif name is None or (f[0], len(f)) not in (("base", 5), ("count", 3), ("file", 3)):
            return None
        else:
            out[name].append(f)
    return out


def text(groups: Groups) -> str:
    out = ["N3OVERLAY\t1"]
    for name, rows in groups.items():
        out += ["group\t" + name] + ["\t".join(r) for r in rows]
    return "\n".join(out + ["end"]) + "\n"


def stale(root: str, rows: List[List[str]]) -> str:
    """Why the game would refuse the group (the loader's rules), "" = it is good."""
    for r in rows:
        try:
            if r[0] == "count":
                if count_of(root, r[1]) != int(r[2]):
                    return f"the number of files {r[1]} changed"
                continue
            st = os.stat(_game(root, r[1]) if r[0] == "base" else file_of(root, r[1]))
            same = st.st_size == int(r[2])
            if same and r[0] == "base" and _EPOCH + st.st_mtime_ns // 100 != int(r[3]):
                same = r[4] != "-" and crc32(_game(root, r[1])) == r[4]
            if not same:
                return r[1] + (" changed" if r[0] == "base" else " in the overlay is damaged")
        except OSError:
            return r[1] + " is missing"
    return ""


def begin(root: str) -> Groups:
    """The list goes first and comes back last: an interrupted write means "no outfits", never half of them."""
    old = read(root) or {}
    if os.path.exists(file_of(root, LIST)):
        os.unlink(file_of(root, LIST))
    return old


def commit(root: str, groups: Groups) -> None:
    groups = {k: v for k, v in groups.items() if any(r[0] == "file" for r in v)}
    keep = {r[1].lower() for v in groups.values() for r in v if r[0] == "file"}
    for sub in ("package", "archive"):
        d = file_of(root, sub)
        if os.path.isdir(d) and not os.path.islink(d):
            for f in os.listdir(d):
                if f"{sub}\\{f}".lower() not in keep:
                    os.unlink(os.path.join(d, f))
            if not os.listdir(d):
                os.rmdir(d)
    if groups:
        write(root, LIST, text(groups).encode("utf-8"))
        return
    for n in (LIST, STATUS, STATE):
        if os.path.exists(file_of(root, n)):
            os.unlink(file_of(root, n))
    d = directory(root)
    if os.path.isdir(d) and not os.path.islink(d) and not os.listdir(d):
        os.rmdir(d)


def file_row(root: str, rel: str) -> List[str]:
    return ["file", rel, str(os.path.getsize(file_of(root, rel)))]


# ---- the old way (up to 2.0.27): outfits written into the game's own files. Put back once, checked by hash (OldBake.cs) ----
def _sha(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest().upper()


def _fdata_names(rdx: str) -> List[str]:
    with open(rdx, "rb") as fh:
        d = fh.read()
    return [f"0x{struct.unpack_from('<I', d, i + 4)[0]:08x}.fdata" for i in range(0, len(d) - 7, 8)]


def old_bake_present(root: str) -> bool:
    p = os.path.join(root, "package")
    return any(os.path.exists(os.path.join(p, n)) for n in (OLD_STATE, "root.rdb" + ORIG, "root.rdx" + ORIG)) or _old_layer(root) is not None


def _old_layer(root: str) -> Optional[List[str]]:
    """The body-mask files an older Mod Forge put into archive/ (only when they are exactly what it wrote)."""
    d = os.path.join(root, "archive")
    try:
        with open(os.path.join(d, "shrine-bodymask.json"), encoding="utf-8-sig") as fh:
            st = json.load(fh)
    except (OSError, ValueError):
        return None
    out = []
    for stem, key in (("lfm_order", "orderSha256"), ("load_inf", "infSha256"), ("archive", "archiveSha256")):
        for n in (f"{stem}_31.bin", f"{stem}_31.bin.stale"):
            p = os.path.join(d, n)
            if os.path.isfile(p):
                if os.path.islink(p) or _sha(p) != str(st.get(key, "")).upper():
                    return None
                out.append(p)
    return out + [os.path.join(d, "shrine-bodymask.fp"), os.path.join(d, "shrine-bodymask.json")]


def restore_old_bake(root: str, own_names: Callable[[], Set[str]]) -> bool:
    layer = _old_layer(root)

    def drop_layer():
        for p in layer or []:
            if os.path.isfile(p):
                os.unlink(p)
    pkg = os.path.join(root, "package")
    sp = os.path.join(pkg, OLD_STATE)
    names = ("root.rdb", "root.rdx")
    real = [os.path.join(pkg, n) for n in names]
    orig = [r + ORIG for r in real]
    if not os.path.exists(sp) and not any(os.path.exists(o) for o in orig):
        drop_layer()
        return layer is not None
    for p in real + orig + [sp]:
        if os.path.islink(p):
            raise IOError(f"package/{os.path.basename(p)} is a link." + _HELP)
    st: dict = {}
    try:
        with open(sp, encoding="utf-8-sig") as fh:
            st = json.load(fh)
    except (OSError, ValueError):
        pass
    was = [str(st.get(k) or "").upper() for k in ("origRdbSha256", "origRdxSha256")]
    baked = [str(st.get(k) or "").upper() for k in ("patchedRdbSha256", "patchedRdxSha256")]
    managed = {os.path.basename(str(m)).lower() for m in st.get("managedFdatas") or []}
    put = [False, False]
    for i in (0, 1):  # decide for both files before touching either
        now, kept = _sha(real[i]), _sha(orig[i]) if os.path.isfile(orig[i]) else ""
        if now in (was[i], kept):
            continue
        if now == baked[i]:
            if not kept:
                raise IOError(f"The original package/{names[i]} that outfit mods replaced is gone." + _HELP)
            if was[i] and kept != was[i]:
                raise IOError(f"The saved original of package/{names[i]} is damaged." + _HELP)
            put[i] = True
        elif not baked[i]:  # the state file is lost: ours only when all it adds are data files of our own outfits
            if not os.path.isfile(orig[1]):
                raise IOError(f"Mod Forge cannot tell whether package/{names[i]} is the original." + _HELP)
            more = [n for n in _fdata_names(real[1]) if n not in set(_fdata_names(orig[1]))]
            own = own_names() if more else set()
            ours = [n for n in more if n in own]
            if more and len(ours) == len(more) and kept:
                put[i] = True
                managed |= set(more)
            elif ours or any(n.startswith("0xf") for n in more):
                raise IOError(f"Mod Forge cannot tell whether package/{names[i]} is the original." + _HELP)
        elif managed & set(_fdata_names(real[1])):
            raise IOError(f"Another program changed package/{names[i]} while outfits were in it." + _HELP)
        # else: Steam wrote a newer one; that is the original now
    vanilla = set(_fdata_names(orig[1] if put[1] else real[1]))
    if not vanilla:
        raise IOError("package/root.rdx cannot be read." + _HELP)
    drop_layer()
    for i in (0, 1):
        if put[i]:
            with open(orig[i], "rb") as fh:
                _atomic(real[i], fh.read())
            if _sha(real[i]) != _sha(orig[i]):
                raise IOError(f"package/{names[i]} could not be put back; its original is still there as {names[i]}{ORIG}.")
    for n in managed:
        p = os.path.join(pkg, n)
        if n.endswith(".fdata") and n not in vanilla and os.path.isfile(p) and not os.path.islink(p):
            os.unlink(p)
    for p in orig + [sp]:  # state last: a crash before that only repeats this
        if os.path.exists(p):
            os.unlink(p)
    return True


# ---- can the game use it? ----
_LOADERS = ("dinput8.dll", "winmm.dll", "version.dll", "dxgi.dll", "dsound.dll", "winhttp.dll", "wininet.dll", "d3d11.dll", "d3d12.dll", "xinput1_3.dll", "xinput1_4.dll")


def loader_version(path: str) -> int:
    """0 = not an Ultimate ASI Loader, else its major version."""
    try:
        with open(path, "rb") as fh:
            d = fh.read(64 << 20)
    except OSError:
        return 0
    if b"IsUltimateASILoader" not in d:
        return 0
    at = d.find(b"\xbd\x04\xef\xfe")
    return max(1, struct.unpack_from("<I", d, at + 8)[0] >> 16) if at >= 0 and at + 12 <= len(d) else 1


def problem(root: str, outfits_on: bool) -> str:
    """One plain sentence when outfits that are on will not show in the game, else ""."""
    groups = read(root)
    if not groups:
        return ""
    if not os.path.isfile(forge_layout.at(root, mod_catalog.OUTFITS.dir, mod_catalog.OUTFITS.stem + ".dll")):
        return f"Outfits do not show in the game: the {mod_catalog.OUTFITS.shown} mod is not installed. Run Setup again."
    if not outfits_on:
        return f"Outfits do not show in the game: the {mod_catalog.OUTFITS.shown} mod is switched off. Turn it on on the Mods page."
    try:
        here = {n.lower(): n for n in os.listdir(root)}
    except OSError:
        return ""
    best = max([loader_version(os.path.join(root, here[n])) for n in _LOADERS if n in here] or [0])
    if best == 0:
        return ("Outfits do not show in the game: dinput8.dll in the game folder belongs to another mod. Run Setup again to put ours back."
                if "dinput8.dll" in here else "Outfits do not show in the game: dinput8.dll is missing from the game folder. Run Setup again.")
    if best < LOADER_MAJOR:
        return f"Outfits do not show in the game: dinput8.dll is an older version ({best}) that cannot do it. Run Setup again to update it."
    try:
        if os.path.getmtime(file_of(root, STATUS)) >= os.path.getmtime(file_of(root, LIST)):
            with open(file_of(root, STATUS), encoding="utf-8") as fh:
                for ln in fh:
                    f = ln.rstrip("\r\n").split("\t")
                    if len(f) >= 4 and f[0] == "off":
                        return f"The last game start left {'body masks' if f[1] == MASKS else 'outfits'} off: {f[3]}."
    except (OSError, UnicodeDecodeError):
        pass
    return ""


def move_in(new_dir: str, root: str, names: List[str]) -> None:
    for n in names:
        if os.path.isfile(os.path.join(new_dir, n)):
            dst = file_of(root, "package\\" + n)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.move(os.path.join(new_dir, n), dst)
