"""Native Koei Tecmo RDB/RDX/.fdata + loose-file (.g1m/.g1t) outfit/skin mod engine (Linux/SteamOS parity).

Mirrors launcher/forge-core/RdbSkins.cs:
- Supports Yumia RDB mods (*.yumiamod.json + *.fdata) and loose-file outfit mods
  (nioh3modmanifest.json + common/0xXXXXXXXX.g1m/.g1t + optional *-BodyPartMask.ini).
- Supports .zip (built-in zipfile), .rar / .7z (bsdtar / tar / 7z / unrar), and folders.
- Builds the changed root.rdb / root.rdx and the outfits' .fdata in Mods/Outfits/overlay (outfit_overlay.py). The game's
  package/ is only read.
"""
from __future__ import annotations

import base64
from dataclasses import dataclass, field
import json
import os
import re
import shutil
import stat
import struct
import subprocess
import tempfile
import time
import uuid
import zipfile
from typing import Dict, List, Optional, Set, Tuple
import forge_layout
import outfit_origin
import outfit_overlay

SKIN_PREFIX = "skins/"
SKINS_FOLDER = "shrine-skins"
SKIN_MANIFEST = "skin.json"
MAX_ENTRY_BYTES = 256 * 1024 * 1024
FLAG_EXTERNAL_FDATA = 0x00020000
FLAG_COMPRESSION_MASK = 0x03F00000

_HEX_ASSET_RX = re.compile(
    r"^0x([0-9A-Fa-f]{1,8})\.(g1m|g1t|g1a|g1e|g1h|g1n|g1p|g1s|g1co|g1em|g1mx|g1es|g1cox|ktid|rigbin|kscl|sclshape|oidex|kidsobjdb|file)$",
    re.IGNORECASE,
)
_YUMIA_JSON_RX = re.compile(r"^(?:0x)?([0-9A-Fa-f]{1,8})\.yumiamod\.json$", re.IGNORECASE)
_VALID_SLUG_RX = re.compile(r"^[a-z0-9][a-z0-9_-]{0,63}$")


def _is_link(path: str) -> bool:
    try:
        return stat.S_ISLNK(os.lstat(path).st_mode)
    except OSError:
        return False


def is_skin_mod_name(name: str) -> bool:
    return bool(name and name.lower().startswith(SKIN_PREFIX))


def parse_skin_slug(name: str) -> Optional[str]:
    if not is_skin_mod_name(name):
        return None
    slug = name[len(SKIN_PREFIX):]
    return slug if _VALID_SLUG_RX.match(slug) else None


def is_yumia_injector_tool(path: str) -> bool:
    if not path:
        return False
    fn = os.path.basename(path.rstrip("\\/")).lower()
    return "yumia_mod_insert" in fn and fn.endswith(".exe")


def is_supported_archive(path: str) -> bool:
    if not path or not os.path.isfile(path):
        return False
    low = path.lower()
    return low.endswith(".zip") or low.endswith(".rar") or low.endswith(".7z")


def _rar_in_parts(path: str) -> bool:
    """x.partN.rar, or x.rar with x.r00 beside it, or the archive says so itself."""
    folder, name = os.path.split(os.path.abspath(path))
    if re.search(r"\.part\d+\.rar$", name, re.I) or (name[:-4] + ".r00").lower() in (n.lower() for n in os.listdir(folder)):
        return True
    with open(path, "rb") as f:
        head = f.read(32)
    if head.startswith(b"Rar!\x1a\x07\x00"):
        return len(head) > 10 and head[9] == 0x73 and bool(head[10] & 1)
    return head.startswith(b"Rar!\x1a\x07\x01\x00") and not _single_rar5(head)


def _single_rar5(head: bytes) -> bool:
    at = 12  # after the mark and a checksum
    def number():
        nonlocal at
        value = shift = 0
        while at < len(head):
            b = head[at]
            at += 1
            value |= (b & 127) << shift
            shift += 7
            if not b & 128:
                break
        return value
    number()  # length
    kind, flags = number(), number()
    if flags & 1:
        number()
    return kind != 1 or not number() & 1


def _archive_tools(path: str, dest_dir: str) -> List[List[str]]:
    """The programs that can unpack it, the best one first. tar is bsdtar on some systems: it is the last one for .rar, and never for one
    in several parts, because it gives wrong files for that without an error (forge-core/ArchiveTools.cs)."""
    tar = [["tar", "-xf", path, "-C", dest_dir], ["bsdtar", "-xf", path, "-C", dest_dir]]
    seven = [[name, "x", "-y", "-p-", f"-o{dest_dir}", path] for name in ("7z", "7zz", "7za")]
    if not path.lower().endswith(".rar"):
        return tar + seven
    return [["unrar", "x", "-y", "-p-", path, dest_dir + os.sep]] + seven + ([] if _rar_in_parts(path) else tar)


def extract_archive_safe(archive_path: str, dest_dir: str) -> None:
    if not archive_path or not os.path.isfile(archive_path) or _is_link(archive_path):
        raise IOError("Archive not found or is a link.")
    os.makedirs(dest_dir, exist_ok=True)
    dest_full = os.path.abspath(dest_dir).rstrip("\\/") + os.sep
    low = archive_path.lower()
    if low.endswith(".zip"):
        with zipfile.ZipFile(archive_path, "r") as zf:
            for info in zf.infolist():
                name = info.filename.replace("\\", "/").lstrip("/")
                if not name or name.endswith("/"):
                    continue
                parts = [p for p in name.split("/") if p]
                if not parts or any(p in (".", "..") for p in parts):
                    raise IOError("Archive contains an unsafe path leaving the folder.")
                if info.file_size > MAX_ENTRY_BYTES:
                    raise IOError("Archive entry exceeds 256 MB size limit.")
                target = os.path.abspath(os.path.join(dest_dir, *parts))
                if not target.startswith(dest_full):
                    raise IOError("Archive contains an unsafe path leaving the folder.")
                os.makedirs(os.path.dirname(target), exist_ok=True)
                data = zf.read(info)
                if len(data) > MAX_ENTRY_BYTES:
                    raise IOError("Archive entry exceeds 256 MB size limit.")
                with open(target, "wb") as out:
                    out.write(data)
        return

    extracted = locked = False
    last_err = ""
    archive_path = os.path.abspath(archive_path)
    env = dict(os.environ)
    if "utf" not in (env.get("LC_ALL") or env.get("LC_CTYPE") or env.get("LANG") or "").lower():
        env["LC_ALL"] = "C.UTF-8"  # without it names with other letters than English ones fail
    for cmd in _archive_tools(archive_path, dest_dir):
        exe = shutil.which(cmd[0])
        if not exe:
            continue
        try:
            proc = subprocess.run([exe] + cmd[1:], capture_output=True, text=True, errors="replace", timeout=60, stdin=subprocess.DEVNULL, env=env)
            if proc.returncode == 0:
                extracted = True
                break
            last_err = (proc.stderr or proc.stdout or "").strip()
            if re.search("password|encrypt", last_err, re.I):
                locked = True
                break
        except subprocess.TimeoutExpired:
            last_err = "Timed out while extracting archive."
        except OSError as exc:
            last_err = str(exc)
    if locked:
        raise IOError("This archive has a password. Unpack it yourself and drop the folder.")
    if not extracted:
        need = "unrar" if low.endswith(".rar") else "bsdtar or 7z"
        raise IOError(f"Could not extract {os.path.basename(archive_path)} (install {need}, or unpack it yourself and drop the folder). {last_err}".strip())

    for root_d, dirs, files in os.walk(dest_dir):
        for name in list(dirs) + list(files):
            full = os.path.abspath(os.path.join(root_d, name))
            if not full.startswith(dest_full) or _is_link(full):
                raise IOError("Archive contained an unsafe link or path.")
            if os.path.isfile(full) and os.path.getsize(full) > MAX_ENTRY_BYTES:
                raise IOError("Archive contains a file larger than 256 MB.")


@dataclass
class SkinRecord:
    slug: str
    display_name: str
    description: str = ""
    kind: str = "loose"  # "yumia" or "loose"
    enabled: bool = False
    enabled_at: int = 0  # .NET ticks of the last turn-on: on files two outfits share, the later one wins
    fdata_hash: int = 0
    asset_count: int = 0
    asset_hashes: List[int] = field(default_factory=list)
    body_part_masks: List[str] = field(default_factory=list)
    size: int = 0
    game: str = ""  # outfit_origin: the game it was made for ("" = unclear)


def _clean_text(raw: str, max_len: int) -> str:
    if not raw or not raw.strip():
        return ""
    cleaned = "".join(" " if ord(c) < 32 else c for c in raw)
    return " ".join(cleaned.split())[:max_len].strip()


def clean_skin_display_name(raw: str) -> str:
    if not raw or not raw.strip():
        return "Outfit Mod"
    s = re.sub(r"\s*\(\d+\)\s*$", "", raw)
    s = re.sub(r"\s+\d{1,6}\s+\d+(?:\.\d+)*\s+\d{4}-\d{2}-\d{2}T\d{2}-\d{2}Z(?:\s+[A-Za-z0-9_-]{6,})?$", "", s)
    s = re.sub(r"-\d{1,6}-\d+(?:-\d+)*-\d{9,}$", "", s)
    s = s.replace("_", " ").strip() or raw.strip()
    s = _clean_text(s, 70)
    if s and s == s.lower():
        s = s.title()
    return s


def _make_slug(display_name: str, skins_root: str) -> str:
    base = re.sub(r"[^a-z0-9]+", "-", (display_name or "skin").lower()).strip("-")[:48].strip("-") or "skin"
    cand = base
    n = 2
    while os.path.exists(os.path.join(skins_root, cand)):
        cand = f"{base}-{n}"
        n += 1
    return cand


def _compute_skin_fdata_hash(slug: str, forbidden: Set[int]) -> int:
    h = 2166136261
    for b in f"shrine-skin:{slug.lower()}".encode("utf-8"):
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    cand = 0xF0000000 | (h & 0x0EFFFFFF)
    while cand == 0 or cand in forbidden:
        cand = 0xF0000000 | ((cand + 1) & 0x0EFFFFFF)
    return cand


def _inspect_dir_as_skin(directory: str, orig_drop: str, single_yumia: bool = False) -> Optional[dict]:
    if not os.path.isdir(directory) or _is_link(directory):
        return None
    all_files: List[str] = []
    for root_d, _dirs, files in os.walk(directory):
        if _is_link(root_d):
            continue
        for fn in files:
            fp = os.path.join(root_d, fn)
            if not _is_link(fp):
                all_files.append(fp)
    if not single_yumia:
        if any(f.lower().endswith((".asi", ".dll")) for f in all_files):
            return None

    yumia_jsons = [f for f in all_files if _YUMIA_JSON_RX.match(os.path.basename(f))]
    if single_yumia and orig_drop.lower().endswith(".yumiamod.json"):
        yumia_jsons = [orig_drop]
    for yj in yumia_jsons:
        ydir = os.path.dirname(yj)
        mhex = _YUMIA_JSON_RX.match(os.path.basename(yj)).group(1).lower()
        fdata = next(
            (os.path.join(ydir, n) for n in os.listdir(ydir)
             if n.lower().endswith(".fdata") and os.path.splitext(n)[0].lower().endswith(mhex)),
            None,
        )
        if not fdata:
            try:
                obj = json.loads(open(yj, "r", encoding="utf-8").read())
                fh = int(obj["fdata_hash"])
                expect = f"0x{fh:08x}.fdata"
                fdata = next((os.path.join(ydir, n) for n in os.listdir(ydir) if n.lower() == expect), None)
            except Exception:
                fdata = None
        if fdata and os.path.isfile(fdata) and not _is_link(fdata):
            return {
                "kind": "yumia",
                "display_name": clean_skin_display_name(os.path.splitext(os.path.basename(orig_drop.rstrip("\\/")))[0]),
                "description": "RDB outfit archive",
                "yumia_json": yj,
                "yumia_fdata": fdata,
            }

    manifest = next((f for f in all_files if os.path.basename(f).lower() == "nioh3modmanifest.json"), None)
    loose = sorted([f for f in all_files if _HEX_ASSET_RX.match(os.path.basename(f))], key=lambda p: os.path.basename(p).lower())
    if not loose:
        return None
    display_name = ""
    desc = ""
    if manifest:
        try:
            obj = json.loads(open(manifest, "r", encoding="utf-8", errors="replace").read())
            if obj.get("mod_name"):
                display_name = clean_skin_display_name(str(obj["mod_name"]))
            if obj.get("description"):
                desc = _clean_text(str(obj["description"]), 140)
        except Exception:
            pass
    if not display_name:
        display_name = clean_skin_display_name(os.path.splitext(os.path.basename(orig_drop.rstrip("\\/")))[0])
    masks = [f for f in all_files if "bodypartmask" in os.path.basename(f).lower() and f.lower().endswith(".ini")]
    return {
        "kind": "loose",
        "display_name": display_name,
        "description": desc,
        "loose_files": loose,
        "body_part_masks": masks,
    }


def _detect_skin_source(path: str) -> Tuple[Optional[dict], Optional[str]]:
    if not path or _is_link(path):
        return None, None
    path = os.path.abspath(path)
    owned = None
    if os.path.isfile(path):
        fn = os.path.basename(path)
        if is_supported_archive(path):
            owned = tempfile.mkdtemp(prefix="shrine-skin-")
            extract_archive_safe(path, owned)
            return _inspect_dir_as_skin(owned, path, False), owned
        if _YUMIA_JSON_RX.match(fn) or fn.lower().endswith(".fdata"):
            return _inspect_dir_as_skin(os.path.dirname(path), path, True), None
        return None, None
    if os.path.isdir(path):
        return _inspect_dir_as_skin(path, path, False), None
    return None, None


def looks_like_skin_pack(path: str) -> bool:
    owned = None
    try:
        det, owned = _detect_skin_source(path)
        return det is not None
    except Exception:
        return False
    finally:
        if owned:
            shutil.rmtree(owned, ignore_errors=True)


def _atomic_write(path: str, data: bytes) -> None:
    tmp = f"{path}.shrine-tmp-{uuid.uuid4().hex}"
    with open(tmp, "wb") as fh:
        fh.write(data)
    os.replace(tmp, path)


def _save_skin_record(skin_dir: str, rec: SkinRecord) -> None:
    path = os.path.join(skin_dir, SKIN_MANIFEST)
    known = {}  # keys only Mod Forge for Windows uses (options, body parts) stay
    if os.path.isfile(path) and not _is_link(path):
        try:
            with open(path, "r", encoding="utf-8") as fh:
                known = json.load(fh)
        except (OSError, ValueError):
            pass
    payload = json.dumps({
        **(known if isinstance(known, dict) else {}),
        "schema": 1,
        "slug": rec.slug,
        "displayName": rec.display_name,
        "description": rec.description,
        "kind": rec.kind,
        "enabled": rec.enabled,
        "enabledAt": str(rec.enabled_at),
        "fdataHash": rec.fdata_hash,
        "assetCount": rec.asset_count,
        "assetHashes": rec.asset_hashes,
        "bodyPartMasks": rec.body_part_masks,
        "bytes": rec.size,
        "game": rec.game,
    }).encode("utf-8")
    _atomic_write(path, payload)


def _load_skin_record(skin_dir: str, slug: str) -> Optional[SkinRecord]:
    p = os.path.join(skin_dir, SKIN_MANIFEST)
    if not os.path.isfile(p) or _is_link(p):
        return None
    try:
        obj = json.loads(open(p, "r", encoding="utf-8").read())
        hashes = [int(x) for x in obj.get("assetHashes", [])]
        return SkinRecord(
            slug=slug,
            display_name=str(obj.get("displayName") or slug),
            description=str(obj.get("description") or ""),
            kind=str(obj.get("kind") or "loose"),
            enabled=bool(obj.get("enabled", False)),
            enabled_at=int(obj.get("enabledAt") or 0),
            fdata_hash=int(obj.get("fdataHash") or 0),
            asset_count=int(obj.get("assetCount") or len(hashes)),
            asset_hashes=hashes,
            body_part_masks=[str(x) for x in obj.get("bodyPartMasks", [])],
            size=int(obj.get("bytes") or 0),
            game=str(obj.get("game") or ""),
        )
    except Exception:
        return None


def read_all(root: str) -> List[SkinRecord]:
    out: List[SkinRecord] = []
    if not root:
        return out
    skins_root = forge_layout.at(root, SKINS_FOLDER)
    if not os.path.isdir(skins_root) or _is_link(skins_root):
        return out
    for slug in sorted(os.listdir(skins_root), key=str.lower):
        d = os.path.join(skins_root, slug)
        if not os.path.isdir(d) or _is_link(d) or not _VALID_SLUG_RX.match(slug):
            continue
        rec = _load_skin_record(d, slug)
        if rec:
            out.append(rec)
    return out


def bake_order(skins: List[SkinRecord]) -> List[SkinRecord]:
    """Oldest turn-on first, so the outfit turned on last wins (RdbSkins.cs BakeOrder)."""
    return sorted(skins, key=lambda s: (s.enabled_at, s.slug.lower()))


def nothing_left(skins: List[SkinRecord]) -> List[SkinRecord]:
    """Outfits that are on, but every file of them is another one's that was turned on later: nothing of them is in the game."""
    on = bake_order([s for s in skins if s.enabled and s.asset_hashes])
    return [s for i, s in enumerate(on) if set(s.asset_hashes) <= {h for later in on[i + 1:] for h in later.asset_hashes}]


def in_game(rdb: str, files: Set[int]) -> Set[int]:
    """Which of these files the game's own list has."""
    with open(rdb, "rb") as fh:
        return set(_index_vanilla_rdb(fh.read(), files))


def keep_nioh1(root: str, source: str, name: str) -> SkinRecord:
    """A Nioh 1 outfit goes into the list with all its files as they came (RdbSkins.cs KeepNioh1)."""
    skins_root = forge_layout.at(root, SKINS_FOLDER)
    os.makedirs(skins_root, exist_ok=True)
    rec = SkinRecord(slug=_make_slug(name, skins_root), display_name=name, description="", kind=outfit_origin.KEPT_KIND, enabled=False, game="nioh1")
    skin_dir = os.path.join(skins_root, rec.slug)
    try:
        for src in outfit_origin.files_of(source):
            dst = os.path.join(skin_dir, outfit_origin.KEPT_FOLDER, os.path.relpath(src, source))
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.copy2(src, dst)
            rec.size += os.path.getsize(dst)
        _save_skin_record(skin_dir, rec)
    except Exception:
        shutil.rmtree(skin_dir, ignore_errors=True)
        raise
    return rec


def take_older_outfit(root: str, path: str) -> Optional[SkinRecord]:
    """A dropped Nioh 1 outfit is kept in the list; one for Nioh 2 is refused in plain words. None: neither, nothing was done."""
    owned = None
    try:
        folder = path
        if os.path.isfile(path):
            if not is_supported_archive(path):
                return None
            if path.lower().endswith(".zip"):
                try:
                    with zipfile.ZipFile(path) as z:
                        if not outfit_origin.mesh_swap(z.namelist()):
                            return None
                except zipfile.BadZipFile:
                    return None
            owned = folder = tempfile.mkdtemp(prefix="shrine-n1-")
            try:
                extract_archive_safe(path, owned)
            except (IOError, zipfile.BadZipFile):
                return None  # the next importer says why
        if not os.path.isdir(folder) or _is_link(folder):
            return None
        game = outfit_origin.of_mesh_swap_folder(folder)
        if game == "nioh2":
            raise IOError("This is a Nioh 2 outfit. Only Mod Forge for Windows can bring it in so far.")
        if game != "nioh1":
            return None
        name = os.path.basename(path.rstrip("\\/"))
        return keep_nioh1(root, folder, clean_skin_display_name(os.path.splitext(name)[0] if owned else name))
    finally:
        if owned:
            shutil.rmtree(owned, ignore_errors=True)


def _parse_rdx(data: bytes) -> List[Tuple[int, int]]:
    return [struct.unpack_from("<H2xI", data, i) for i in range(0, len(data) - 7, 8)]


def _read_used_fdata_hashes(root: str) -> Set[int]:
    used: Set[int] = set()
    rdx = os.path.join(root, "package", "root.rdx")
    if os.path.isfile(rdx) and not _is_link(rdx):
        try:
            for _idx, fh in _parse_rdx(open(rdx, "rb").read()):
                used.add(fh)
        except OSError:
            pass
    for sk in read_all(root):
        used.add(sk.fdata_hash)
    return used


def import_skin(root: str, source_path: str) -> Tuple[SkinRecord, str]:
    owned = None
    try:
        det, owned = _detect_skin_source(source_path)
        if not det:
            raise IOError("No Nioh 3 outfit/skin files found.")
        skins_root = forge_layout.at(root, SKINS_FOLDER)
        os.makedirs(skins_root, exist_ok=True)
        slug = _make_slug(det["display_name"], skins_root)
        skin_dir = os.path.join(skins_root, slug)
        os.makedirs(skin_dir, exist_ok=True)
        rec = SkinRecord(slug=slug, display_name=det["display_name"], description=det.get("description", ""), kind=det["kind"], enabled=False)
        try:
            if det["kind"] == "yumia":
                yobj = json.loads(open(det["yumia_json"], "r", encoding="utf-8").read())
                rec.fdata_hash = int(yobj["fdata_hash"])
                seen: Set[int] = set()
                for f in yobj.get("files", []):
                    nh = int(f["name_hash"])
                    if nh not in seen:
                        seen.add(nh)
                        rec.asset_hashes.append(nh)
                rec.asset_count = len(rec.asset_hashes)
                hx = f"0x{rec.fdata_hash:08x}"
                shutil.copy2(det["yumia_json"], os.path.join(skin_dir, f"{hx}.yumiamod.json"))
                shutil.copy2(det["yumia_fdata"], os.path.join(skin_dir, f"{hx}.fdata"))
                rec.size = os.path.getsize(det["yumia_fdata"])
            else:
                fdir = os.path.join(skin_dir, "files")
                os.makedirs(fdir, exist_ok=True)
                seen = set()
                total = 0
                for src in det["loose_files"]:
                    fn = os.path.basename(src)
                    m = _HEX_ASSET_RX.match(fn)
                    if not m:
                        continue
                    nh = int(m.group(1), 16)
                    if nh in seen:
                        continue
                    seen.add(nh)
                    dst = os.path.join(fdir, fn)
                    shutil.copy2(src, dst)
                    total += os.path.getsize(dst)
                    rec.asset_hashes.append(nh)
                rec.asset_count = len(rec.asset_hashes)
                rec.size = total
                rec.fdata_hash = _compute_skin_fdata_hash(slug, _read_used_fdata_hashes(root))
                if det.get("body_part_masks"):
                    mdir = os.path.join(skin_dir, "masks")
                    os.makedirs(mdir, exist_ok=True)
                    for mf in det["body_part_masks"]:
                        mn = os.path.basename(mf)
                        dst = os.path.join(mdir, mn)
                        if not os.path.exists(dst):
                            shutil.copy2(mf, dst)
                            rec.body_part_masks.append(mn)
            outfit_origin.fill(root, [rec])
            _save_skin_record(skin_dir, rec)
        except Exception:
            shutil.rmtree(skin_dir, ignore_errors=True)
            raise
        kdesc = "RDB outfit" if rec.kind == "yumia" else "loose-file outfit"
        msg = f'Imported "{rec.display_name}" ({kdesc}, {rec.asset_count} asset(s)) into Skins — starts Off.'
        return rec, msg
    finally:
        if owned:
            shutil.rmtree(owned, ignore_errors=True)


def _decode_loc(buf: bytes, loc_off: int, loc_len: int) -> Optional[Tuple[int, int]]:
    if loc_len == 13:
        foff = struct.unpack_from("<I", buf, loc_off + 2)[0]
        fidx = struct.unpack_from("<H", buf, loc_off + 10)[0]
        return foff, fidx
    if loc_len == 17:
        hi = struct.unpack_from("<I", buf, loc_off + 2)[0] & 0x7FFFFFFF
        lo = struct.unpack_from("<I", buf, loc_off + 6)[0]
        fidx = struct.unpack_from("<H", buf, loc_off + 14)[0]
        return (hi << 32) | lo, fidx
    return None


def _encode_varint(val: int) -> bytes:
    if 0 <= val < 0x80000000:
        return struct.pack("<I", val)
    return struct.pack("<II", ((val >> 32) & 0x7FFFFFFF) | 0x80000000, val & 0xFFFFFFFF)


def _build_rdb_location(fdata_off: int, fdata_esize: int, fdata_idx: int) -> bytes:
    return b"\x01\x04" + _encode_varint(fdata_off) + _encode_varint(fdata_esize) + struct.pack("<HB", fdata_idx, 0)


def _index_vanilla_rdb(rdb: bytes, wanted: Set[int]) -> Dict[int, dict]:
    found: Dict[int, dict] = {}
    if len(rdb) < 32:
        return found
    off = struct.unpack_from("<I", rdb, 8)[0]
    while off + 48 <= len(rdb) and len(found) < len(wanted):
        if rdb[off:off + 4] != b"IDRK":
            break
        esize, ssize, _fsize = struct.unpack_from("<3Q", rdb, off + 8)
        etype, nhash, thash, _flags = struct.unpack_from("<4I", rdb, off + 32)
        if nhash in wanted:
            ex_len = max(0, esize - 48 - ssize)
            r_ex = rdb[off + 48:off + 48 + ex_len]
            loc_off = off + 48 + ex_len
            orig_loc = _decode_loc(rdb, loc_off, ssize) if ssize >= 13 and rdb[loc_off] == 1 else None
            found[nhash] = {
                "entry_type": etype,
                "name_hash": nhash,
                "tkid_hash": thash,
                "r_extra": r_ex,
                "orig_loc": orig_loc,
            }
        step = (esize + 3) & ~3
        if step <= 0:
            break
        off += step
    return found


def _scan_fdata_idrks(fdata_path: str) -> Dict[int, Tuple[int, int, int, int]]:
    out: Dict[int, Tuple[int, int, int, int]] = {}
    with open(fdata_path, "rb") as fh:
        hdr = fh.read(16)
        if len(hdr) < 16 or hdr[:8] != b"PDRK0000":
            raise IOError("Invalid .fdata header (expected PDRK0000).")
        fh.seek(struct.unpack_from("<I", hdr, 8)[0])
        fsize_total = os.path.getsize(fdata_path)
        while fh.tell() + 48 <= fsize_total:
            start = fh.tell()
            ih = fh.read(48)
            if ih[:4] != b"IDRK":
                fh.seek(start + 4)
                continue
            esize, _ssize, unc_size = struct.unpack_from("<3Q", ih, 8)
            _etype, nhash, _thash, flags = struct.unpack_from("<4I", ih, 32)
            out[nhash] = (start, esize, unc_size, flags)
            nxt = start + ((esize + 3) & ~3)
            if nxt <= start or nxt > fsize_total:
                break
            fh.seek(nxt)
    return out


def sync_package_rdb(root: str, force_vanilla: bool = False) -> None:
    pkg = os.path.join(root, "package")
    rdb_path = os.path.join(pkg, "root.rdb")
    rdx_path = os.path.join(pkg, "root.rdx")
    skins = read_all(root)
    enabled = [] if force_vanilla else bake_order([s for s in skins if s.enabled])
    if not (os.path.isdir(pkg) and os.path.isfile(rdb_path) and os.path.isfile(rdx_path)):
        if enabled:
            raise IOError("Nioh 3 package/root.rdb or root.rdx not found.")
        return

    outfit_overlay.restore_old_bake(root, lambda: {f"0x{h:08x}.fdata" for s in skins for h in (s.fdata_hash, _compute_skin_fdata_hash(s.slug, set()))})
    if not enabled:
        groups = outfit_overlay.begin(root)
        groups.pop(outfit_overlay.PACKAGE, None)
        outfit_overlay.commit(root, groups)
        return
    new_dir = outfit_overlay.file_of(root, "new")  # built beside the files in use: a failure leaves the outfits of before
    shutil.rmtree(new_dir, ignore_errors=True)
    os.makedirs(new_dir)
    try:
        _bake_overlay(root, pkg, enabled, new_dir)
    finally:
        shutil.rmtree(new_dir, ignore_errors=True)


def _source_index(rdb: str, rdx: str) -> Tuple[str, str]:
    """yumia_mod_insert_into_rdb.exe keeps the originals as *.original: used when the live root.rdx is that one with more added."""
    b, x = rdb + ".original", rdx + ".original"
    if not (os.path.isfile(b) and os.path.isfile(x)) or _is_link(b) or _is_link(x):
        return rdb, rdx
    had, now = ({h for _i, h in _parse_rdx(open(p, "rb").read())} for p in (x, rdx))
    return (b, x) if had and had < now else (rdb, rdx)


def _bake_overlay(root: str, pkg: str, enabled: List[SkinRecord], new_dir: str) -> None:
    live_rdb, live_rdx = os.path.join(pkg, "root.rdb"), os.path.join(pkg, "root.rdx")
    rows = [outfit_overlay.base_of(root, "package\\root.rdb"), outfit_overlay.base_of(root, "package\\root.rdx")]
    src_rdb, src_rdx = _source_index(live_rdb, live_rdx)
    rdx_orig = open(src_rdx, "rb").read()
    rdb_orig = open(src_rdb, "rb").read()
    rdx_entries = _parse_rdx(rdx_orig)
    max_idx = max((i for i, _h in rdx_entries), default=0)
    used_hashes: Set[int] = {h for _i, h in rdx_entries} | {h for _i, h in _parse_rdx(open(live_rdx, "rb").read())}
    rdx_by_idx = {i: f"0x{h:08x}.fdata" for i, h in rdx_entries}

    loose_wanted = {h for s in enabled if s.kind == "loose" for h in s.asset_hashes}
    vanilla_map = _index_vanilla_rdb(rdb_orig, loose_wanted) if loose_wanted else {}

    appends: List[Tuple[int, int]] = []
    managed: List[str] = []
    reps: Dict[int, dict] = {}

    for sk in enabled:
        skin_dir = forge_layout.at(root, SKINS_FOLDER, sk.slug)
        max_idx += 1
        fidx = max_idx
        fhash = sk.fdata_hash
        if fhash == 0 or fhash in used_hashes:
            fhash = _compute_skin_fdata_hash(sk.slug, used_hashes)
        used_hashes.add(fhash)
        fname = f"0x{fhash:08x}.fdata"
        dst_fdata = os.path.join(new_dir, fname)

        if sk.kind == "yumia":
            orig_hex = f"0x{sk.fdata_hash:08x}"
            src_json = os.path.join(skin_dir, f"{orig_hex}.yumiamod.json")
            src_fdata = os.path.join(skin_dir, f"{orig_hex}.fdata")
            shutil.copy2(src_fdata, dst_fdata)
            yobj = json.loads(open(src_json, "r", encoding="utf-8").read())
            locs = _scan_fdata_idrks(dst_fdata)
            for yf in yobj.get("files", []):
                nh = int(yf["name_hash"])
                if nh not in locs:
                    continue
                foff, fesize, unc, flg = locs[nh]
                reps[nh] = {
                    "name_hash": nh,
                    "tkid_hash": int(yf["tkid_hash"]),
                    "entry_type": int(yf["entry_type"]),
                    "unc_size": unc,
                    "rdb_flags": (flg & FLAG_COMPRESSION_MASK) | FLAG_EXTERNAL_FDATA,
                    "r_extra": base64.b64decode(yf.get("r_extradata", "")),
                    "fidx": fidx,
                    "foff": foff,
                    "fesize": fesize,
                }
        else:
            fdir = os.path.join(skin_dir, "files")
            buf = bytearray(b"PDRK0000" + struct.pack("<II", 16, 0))
            for fn in sorted(os.listdir(fdir), key=str.lower):
                m = _HEX_ASSET_RX.match(fn)
                if not m:
                    continue
                nh = int(m.group(1), 16)
                ve = vanilla_map.get(nh)
                if not ve:
                    continue
                payload = open(os.path.join(fdir, fn), "rb").read()
                f_ex = bytearray(ve["r_extra"])
                if len(f_ex) >= 4 and ve["orig_loc"]:
                    orig_off, orig_idx = ve["orig_loc"]
                    ofn = rdx_by_idx.get(orig_idx)
                    if ofn and os.path.isfile(os.path.join(pkg, ofn)):
                        try:
                            with open(os.path.join(pkg, ofn), "rb") as ofh:
                                ofh.seek(orig_off)
                                ih = ofh.read(52)
                            if len(ih) == 52 and ih[:4] == b"IDRK":
                                f_ex[:4] = ih[48:52]
                        except OSError:
                            pass
                eoff = len(buf)
                fesize = 48 + len(f_ex) + len(payload)
                buf += b"IDRK0000" + struct.pack("<3Q4I", fesize, len(payload), len(payload), ve["entry_type"], nh, ve["tkid_hash"], 0)
                buf += f_ex + payload
                pad = (4 - (len(buf) % 4)) % 4
                if pad:
                    buf += b"\x00" * pad
                reps[nh] = {
                    "name_hash": nh,
                    "tkid_hash": ve["tkid_hash"],
                    "entry_type": ve["entry_type"],
                    "unc_size": len(payload),
                    "rdb_flags": FLAG_EXTERNAL_FDATA,
                    "r_extra": ve["r_extra"],
                    "fidx": fidx,
                    "foff": eoff,
                    "fesize": fesize,
                }
            struct.pack_into("<I", buf, 12, min(len(buf), 0xFFFFFFFF))
            _atomic_write(dst_fdata, bytes(buf))

        appends.append((fidx, fhash))
        managed.append(fname)

    new_rdx = bytearray(rdx_orig)
    for fidx, fhash in appends:
        new_rdx += struct.pack("<H2BI", fidx, 0xFF, 0xFF, fhash)

    hdr_size = struct.unpack_from("<I", rdb_orig, 8)[0]
    new_rdb = bytearray(rdb_orig[:hdr_size])
    off = hdr_size
    while off + 48 <= len(rdb_orig):
        if rdb_orig[off:off + 4] != b"IDRK":
            new_rdb += rdb_orig[off:]
            break
        esize = struct.unpack_from("<Q", rdb_orig, off + 8)[0]
        nhash = struct.unpack_from("<I", rdb_orig, off + 36)[0]
        step = (esize + 3) & ~3
        if step <= 0 or off + step > len(rdb_orig):
            new_rdb += rdb_orig[off:]
            break
        rep = reps.get(nhash)
        if rep:
            loc = _build_rdb_location(rep["foff"], rep["fesize"], rep["fidx"])
            r_ex = rep["r_extra"]
            new_esize = 48 + len(r_ex) + len(loc)
            new_rdb += b"IDRK0000" + struct.pack(
                "<3Q4I", new_esize, len(loc), rep["unc_size"], rep["entry_type"], rep["name_hash"], rep["tkid_hash"], rep["rdb_flags"]
            )
            new_rdb += r_ex + loc
            pad = (4 - (new_esize % 4)) % 4
            if pad:
                new_rdb += b"\x00" * pad
        else:
            new_rdb += rdb_orig[off:off + step]
        off += step

    groups = outfit_overlay.begin(root)
    outfit_overlay.move_in(new_dir, root, managed)
    outfit_overlay.write(root, "package\\root.rdx", bytes(new_rdx))
    outfit_overlay.write(root, "package\\root.rdb", bytes(new_rdb))
    outfit_overlay.write(root, outfit_overlay.STATE, json.dumps({"schema": 1, "lookPlan": 0}).encode("utf-8"))
    groups[outfit_overlay.PACKAGE] = rows + [outfit_overlay.file_row(root, "package\\" + n) for n in ["root.rdb", "root.rdx"] + managed]
    outfit_overlay.commit(root, groups)


def refresh_if_stale(root: str) -> str:
    """Mod Forge start, game closed: rebuild after a game update, move outfits out of the game's files. Returns a problem or ""."""
    try:
        if not root or not os.path.isdir(os.path.join(root, "package")):
            return ""
        on = any(s.enabled for s in read_all(root))
        rows = (outfit_overlay.read(root) or {}).get(outfit_overlay.PACKAGE)
        if outfit_overlay.old_bake_present(root) or (on and (rows is None or outfit_overlay.stale(root, rows))) or (rows and not on):
            sync_package_rdb(root, False)
        return ""
    except (OSError, ValueError, KeyError, struct.error) as ex:
        return f"Outfits could not be rebuilt: {ex}"


def toggle_skin(root: str, slug: str, turned_off: Optional[List[str]] = None) -> bool:
    """The outfit turned on last is the one shown. One that has nothing left to show then is turned off (RdbSkins.cs ToggleSkin);
    turned_off gets the names of those."""
    if not slug or not _VALID_SLUG_RX.match(slug):
        raise IOError("Invalid skin identifier.")
    skin_dir = forge_layout.at(root, SKINS_FOLDER, slug)
    rec = _load_skin_record(skin_dir, slug)
    if not rec:
        raise IOError("Skin metadata not found.")
    if outfit_origin.why_off(rec.kind):
        raise IOError(outfit_origin.WHY_KEPT)
    old_at = rec.enabled_at
    rec.enabled = not rec.enabled
    if rec.enabled:
        ticks = 621355968000000000 + time.time_ns() // 100
        rec.enabled_at = max([ticks] + [s.enabled_at + 1 for s in read_all(root)])
    others = [s for s in read_all(root) if s.slug != rec.slug]
    covered = nothing_left(others + [rec]) if rec.enabled else []

    def save():
        for s in [rec] + covered:
            _save_skin_record(forge_layout.at(root, SKINS_FOLDER, s.slug), s)
    for s in covered:
        s.enabled = False
    try:
        save()
        sync_package_rdb(root, False)
    except Exception:
        rec.enabled = not rec.enabled
        rec.enabled_at = old_at
        for s in covered:
            s.enabled = True
        save()
        raise
    if turned_off is not None:
        turned_off.extend(s.display_name for s in covered)
    return rec.enabled


def delete_skin(root: str, slug: str) -> List[str]:
    if not slug or not _VALID_SLUG_RX.match(slug):
        raise IOError("Invalid skin identifier.")
    skin_dir = forge_layout.at(root, SKINS_FOLDER, slug)
    if not os.path.isdir(skin_dir) or _is_link(skin_dir):
        raise IOError("Skin folder not found.")
    rec = _load_skin_record(skin_dir, slug)
    was_on = bool(rec and rec.enabled)
    shutil.rmtree(skin_dir)
    if was_on:
        sync_package_rdb(root, False)
    return [SKIN_PREFIX + slug]
