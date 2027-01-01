r"""package.py - incremental release packaging: the previous release's assets are the base, only what changed is rewritten.

    py -I tools\fastrel\package.py --prev DIR --prev-version 2.0.27 --version 2.0.28 --out DIR --rebuilt MODULE [MODULE ...]
                                   --forge-exe PATH [--linux-forge reuse|PATH] [--python VENV_PY]

Inputs: --prev holds every asset of the previous release, each already checked against the digest GitHub reports for it
(release.py does that before anything else; verify_prev() here). --rebuilt names the modules built in this run (fastrel plan).

What changes, what is reused:
  * Nioh3ModForge.exe is ALWAYS the one built in this run (--forge-exe, from launcher\shrine\build.ps1 -Verify): a previous
    release's exe is never reused, and packaging without --forge-exe is refused;
  * a zip member is NEW when it is a binary of a rebuilt module, the rebuilt Mod Forge exe, a new Linux tarball, or a text file
    whose repo copy differs from the shipped one (line endings ignored, the shipped line endings kept: the v2.0.7 rule);
  * every other member is the previous release's member: its compressed bytes are copied raw (no recompression), and its
    sha256 comes from the previous zip's own SHA256SUMS.txt. After writing, the raw compressed bytes of every reused member are
    read back and compared (sha256) with the previous zip's, every member passes its CRC (testzip), and every NEW member is
    read back and compared with the bytes that were meant to go in;
  * a zip with no new member is the previous zip, byte for byte (so the Setup payload stays equal and Setup is not rebuilt);
  * a flat asset whose member is unchanged is the previous release's file (hard link, sha from the previous SHA256SUMS.txt, and
    only when that sha equals the previous zip's member sha); a changed one is written and hashed;
  * with the new Mod Forge (release/forge_app.py) both zips are for Windows and hold no Linux tarball (Mod Forge up to 2.0.28 takes no
    zip over 128 MiB: a larger one is refused here), and Nioh3-<version>-linux.zip is made from the manual-setup zip: the tarball in the
    place of the exe. The Setup for Linux carries that one;
  * the zips are checked against the manifests before anything else is written (stage_layout2.audit): a missing, foreign,
    old-layout, test or dump file, a secret or a personal path refuses the package;
  * Nioh3-Setup.exe / Nioh3-Setup-Linux.pyz are rebuilt (in parallel, each with its own clean-folder launch gate) only when the
    manual-setup zip changed; else the previous files are reused.
  * Nioh3-Mod-Forge-Linux.tar.gz with --linux-forge reuse: the previous tarball, but only after rebuilding it from this tree's
    sources + the native binary taken out of the previous tarball gives the same sha256 (proves no packed source changed).
Never reused: a binary of a rebuilt module, the Mod Forge exe (always this run's build, and its ForgeAppVersion must be --version
or it would offer itself an update forever), an updater exe when tools\updater changed (refused: rebuild it with
tools\updater\build-windows.ps1).
"""
import argparse
import hashlib
import importlib.util
import io
import os
import shutil
import struct
import subprocess
import sys
import tarfile
import tempfile
import time
import zipfile
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TEXT = (".md", ".ini", ".ini.default", ".tsv", ".dat", ".url", ".sh", ".cmd", ".txt", ".py")
KEEP = {"SaveSlots-after-exit.pyz", "Nioh3Updater.exe"}
LEGACY_FLAT = (("Nioh3EngineFix.asi", "Performance/EngineFix/Nioh3EngineFix.dll"),
               ("Nioh3Training.asi", "Mods/Training/Nioh3Training.dll"),
               ("Nioh3CamKiProbe.asi", "Mods/CamKi/Nioh3CamKiProbe.dll"))
FORGE_EXE, LINUX_TGZ = "Nioh3ModForge.exe", "Nioh3-Mod-Forge-Linux.tar.gz"
SETUPS = ("Nioh3-Setup.exe", "Nioh3-Setup-Linux.pyz")


def sha(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


def sha_file(p: Path) -> str:
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for blk in iter(lambda: f.read(1 << 20), b""):
            h.update(blk)
    return h.hexdigest()


def read_sums(text: str) -> dict:
    return {ln.split(None, 1)[1].lstrip("*").strip(): ln.split()[0] for ln in text.splitlines() if ln.strip()}


def full_zip_module():
    sys.path.insert(0, str(ROOT / "release"))
    import full_install_zip
    return full_install_zip


def asi_loader():
    sys.path.insert(0, str(ROOT / "release"))
    import asi_loader as m
    return m


def audit(zips, sl) -> None:
    """refuse a zip that is not what the manifests say (stage_layout2.audit). zips: (path, holds the settings files)"""
    for path, inis in zips:
        with zipfile.ZipFile(path) as z:
            bad = sl.audit({n: z.read(n) for n in z.namelist() if not n.endswith("/")}, inis)
        if bad:
            raise SystemExit(f"REFUSED {Path(path).name}: {len(bad)} problem(s)\n  " + "\n  ".join(bad))


def load_layout():
    spec = importlib.util.spec_from_file_location("stage_layout2", ROOT / "release/stage_layout2.py")
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


# ---------------------------------------------------------------- previous release
def verify_prev(prev: Path, digests: dict) -> dict:
    """every previous asset must equal the digest GitHub reports for it ({name: 'sha256:..'}); returns {name: sha}"""
    sums = read_sums((prev / "SHA256SUMS.txt").read_text(encoding="utf-8"))
    out = {}
    missing = [n for n in sums if not (prev / n).is_file()]
    if missing:
        raise SystemExit(f"previous release assets missing in {prev}: {missing}")
    with ThreadPoolExecutor(8) as ex:
        got = dict(zip(sums, ex.map(lambda n: sha_file(prev / n), sums)))
    for n, h in got.items():
        if h != sums[n]:
            raise SystemExit(f"REFUSED reuse: {prev / n} sha256 {h[:12]} != previous SHA256SUMS.txt {sums[n][:12]}")
        d = digests.get(n)
        if d is not None and d != "sha256:" + h:
            raise SystemExit(f"REFUSED reuse: {prev / n} sha256 {h[:12]} != GitHub digest {d}")
        out[n] = h
    if digests:
        nodig = [n for n in sums if n not in digests]
        if nodig:
            raise SystemExit(f"REFUSED reuse: no GitHub digest for {nodig}")
    return out


# ---------------------------------------------------------------- member decisions
def text_source(name: str, sources: dict):
    if name in sources:
        return Path(sources[name])
    base = name.rsplit("/", 1)[-1]
    for d in ("release", "tools/updater", "."):
        p = ROOT / d / base
        if p.is_file():
            return p
    return None


def same_text(new: bytes, old: bytes) -> bool:
    return new.replace(b"\r", b"") == old.replace(b"\r", b"")


def shipped_eol(new: bytes, old: bytes) -> bytes:
    new = new.replace(b"\r\n", b"\n")
    return new.replace(b"\n", b"\r\n") if b"\r\n" in old else new


def module_of(path) -> str:
    """the fastrel module that builds path: mod/<module>/..., or tools/<name> for mod/tools/<name>/..."""
    try:
        parts = Path(path).resolve().relative_to(ROOT).parts
    except ValueError:
        return ""
    if len(parts) > 3 and parts[0] == "mod" and parts[1] == "tools":
        return f"tools/{parts[2]}"
    return parts[1] if len(parts) > 2 and parts[0] == "mod" else ""


LAYOUT_ROOTS = ("Mods/", "Performance/", "Common/")
NEW_BESIDE = {"engine_layout.py": "install_mod.py"}  # a root member newer than the previous zip: added beside the file that needs it


def layout_delta(kind: str, old_names, sl, sources: dict, rebuilt: set, fresh: bool = False):
    """the member set of a zip follows the layout (release/stage_layout2.py SOURCES; the combined zip leaves the player .ini
    files out). -> (add {member: bytes}, drop set). add: a layout member the previous zip lacks, its bytes from this tree (a
    built file only from a module rebuilt in this run). drop: a previous member install_mod lists as RETIRED or RELOCATED.
    Any other previous member under a layout root that the layout no longer has is refused (an unexplained removal),
    but not when players go from the previous version to this one by a fresh install (fresh)."""
    lay = sl.layout
    old = set(old_names)
    player_ini = lambda n: lay.is_player_ini(n)
    if kind == "combined" and any(player_ini(n) for n in old if n.startswith(LAYOUT_ROOTS)):
        raise SystemExit(f"REFUSED: the previous combined zip holds a player .ini; its member rule is not the one this packager knows")
    want = {n for n in sources if kind != "combined" or not player_ini(n)}
    gone = set(lay.RETIRED) | set(lay.RELOCATED)
    drop = {n for n in old if n in gone and n not in want}
    stray = sorted(n for n in old - want - drop if n.startswith(LAYOUT_ROOTS))
    if fresh:
        drop |= set(stray)
    elif stray:
        raise SystemExit(f"REFUSED: the previous {kind} zip holds {stray}: not in the layout and not install_mod RETIRED / "
                         "RELOCATED (an installed copy would never be retired)")
    add = {}
    for n in sorted(want - old):
        src = Path(sources[n])
        if not src.is_file():
            raise SystemExit(f"REFUSED: new {kind} member {n}: {src} does not exist")
        m = module_of(src)
        if m and not n.endswith(TEXT) and m not in rebuilt:
            raise SystemExit(f"REFUSED: new {kind} member {n} comes from {m}, which this run did not rebuild (use --full)")
        add[n] = src.read_bytes()
    for n, beside in NEW_BESIDE.items():
        if beside in old and n not in old:
            add[n] = (ROOT / "release" / n).read_bytes()
    return add, drop


def decide(name: str, old: bytes, sources: dict, rebuilt: set, forge_exe, linux_tgz, updater_exe=None):
    """-> (new bytes or None = keep the previous member, why)"""
    if name == "Nioh3Updater.exe" and updater_exe:
        nb = Path(updater_exe).read_bytes()
        return (nb, "rebuilt updater") if nb != old else (None, "")
    if name == FORGE_EXE:  # rebuilt by default; "reuse" explicitly keeps previous exe when Mod Forge did not change
        if not forge_exe:
            raise SystemExit(f"REFUSED: no rebuilt {FORGE_EXE} (--forge-exe); the previous release's exe is never reused")
        if str(forge_exe) == "reuse":
            return None, ""
        return Path(forge_exe).read_bytes(), "rebuilt Mod Forge"
    if name == LINUX_TGZ:
        return (Path(linux_tgz).read_bytes(), "new Linux Mod Forge") if linux_tgz else (None, "")
    if name in asi_loader().MEMBERS:  # pinned by hash, never carried over from the previous zip
        nb = asi_loader().member(name)
        return (nb, f"Ultimate ASI Loader {asi_loader().VERSION} (pinned)") if nb != old and not (name.endswith(".txt") and same_text(nb, old)) else (None, "")
    if name in KEEP:
        return None, ""
    src = sources.get(name)
    if src is not None and not name.endswith(TEXT) and module_of(src) in rebuilt:
        nb = Path(src).read_bytes()
        return (nb, f"rebuilt {module_of(src)}") if nb != old else (None, "")
    if name.endswith(TEXT):
        p = text_source(name, sources)
        if name == "INSTALL.txt":
            nb = full_zip_module().install_txt().encode()
        elif p is None:
            return None, ""
        else:
            nb = full_zip_module().forge_app.text(name, p.read_bytes())
        if same_text(nb, old):
            return None, ""
        return shipped_eol(nb, old), "text changed"
    return None, ""


# ---------------------------------------------------------------- zips
def _raw_slice(fp, zi: zipfile.ZipInfo) -> bytes:
    """the local header + compressed data of one member, exactly as stored"""
    fp.seek(zi.header_offset)
    head = fp.read(30)
    if head[:4] != b"PK\x03\x04":
        raise ValueError(f"bad local header for {zi.filename}")
    n, m = struct.unpack("<HH", head[26:30])
    if zi.flag_bits & 0x08:
        raise ValueError(f"{zi.filename} uses a data descriptor; raw copy not supported")
    return head + fp.read(n + m + zi.compress_size)


def write_zip_incremental(old_zip: Path, new_zip: Path, new_members: dict, sums_name="SHA256SUMS.txt", add=None, drop=()) -> dict:
    """new_zip = old_zip with new_members[name] = bytes replaced (raw copy of every other member), drop left out, add[name] =
    bytes appended (a layout change) and SHA256SUMS.txt regenerated. Returns {member: sha} of the new zip (without
    SHA256SUMS.txt). Verifies before returning."""
    add, drop = dict(add or {}), set(drop)
    tmp = new_zip.with_name(new_zip.name + ".tmp")
    with zipfile.ZipFile(old_zip) as zo, open(old_zip, "rb") as fo:
        old_sums = read_sums(zo.read(sums_name).decode("utf-8")) if sums_name in zo.namelist() else {}
        infos = [i for i in zo.infolist() if not i.is_dir()]
        names = [i.filename for i in infos if i.filename != sums_name]
        unknown = set(new_members) - set(names)
        if unknown:
            raise ValueError(f"not in {old_zip.name}: {sorted(unknown)}")
        if drop - set(names):
            raise ValueError(f"cannot drop, not in {old_zip.name}: {sorted(drop - set(names))}")
        if set(add) & (set(names) | set(new_members)):
            raise ValueError(f"cannot add, already in {old_zip.name}: {sorted(set(add) & set(names))}")
        names = [n for n in names if n not in drop] + sorted(add)
        sums, reused_raw = {}, {}
        with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED) as zn:
            for zi in infos:
                n = zi.filename
                if n == sums_name or n in drop:
                    continue
                if n in new_members:
                    data = new_members[n]
                    ni = zipfile.ZipInfo(n, date_time=time.localtime(time.time())[:6])
                    ni.compress_type, ni.external_attr = zi.compress_type, zi.external_attr
                    zn.writestr(ni, data)
                    sums[n] = sha(data)
                    continue
                if n not in old_sums:
                    raise ValueError(f"{old_zip.name}: {n} has no line in its SHA256SUMS.txt; cannot reuse it unhashed")
                raw = _raw_slice(fo, zi)
                nz = zipfile.ZipInfo(zi.filename, zi.date_time)
                for a in ("compress_type", "comment", "extra", "create_system", "create_version", "extract_version",
                          "flag_bits", "volume", "internal_attr", "external_attr", "CRC", "compress_size", "file_size"):
                    setattr(nz, a, getattr(zi, a))
                nz.header_offset = zn.fp.tell()
                zn.fp.write(raw)
                zn.start_dir = zn.fp.tell()
                zn.filelist.append(nz)
                zn.NameToInfo[nz.filename] = nz
                zn._didModify = True
                reused_raw[n] = sha(raw[-zi.compress_size:]) if zi.compress_size else sha(b"")
                sums[n] = old_sums[n]
            for n in sorted(add):
                ni = zipfile.ZipInfo(n, date_time=time.localtime(time.time())[:6])
                ni.compress_type = zipfile.ZIP_DEFLATED
                zn.writestr(ni, add[n])
                sums[n] = sha(add[n])
            zn.writestr(sums_name, "".join(f"{h}  {n}\n" for n, h in sorted(sums.items())))
    # verify: same member list and order, reused compressed bytes identical, new members exact, every CRC good
    with zipfile.ZipFile(tmp) as zc, open(tmp, "rb") as fc:
        got = [i.filename for i in zc.infolist() if not i.is_dir() and i.filename != sums_name]
        if got != names:
            raise ValueError(f"{new_zip.name}: member list differs from {old_zip.name}")
        bad = zc.testzip()
        if bad:
            raise ValueError(f"{new_zip.name}: CRC error in {bad}")
        for zi in zc.infolist():
            n = zi.filename
            if n in reused_raw:
                raw = _raw_slice(fc, zi)
                if sha(raw[-zi.compress_size:] if zi.compress_size else b"") != reused_raw[n]:
                    raise ValueError(f"{new_zip.name}: reused member {n} is not byte-identical")
            elif (n in new_members or n in add) and sha(zc.read(n)) != sums[n]:
                raise ValueError(f"{new_zip.name}: new member {n} reads back wrong")
    os.replace(tmp, new_zip)
    return sums


def put(dst: Path, data: bytes) -> None:
    """write a NEW file (never through a hard link to a previous release asset)"""
    if dst.exists():
        dst.unlink()
    dst.write_bytes(data)


def put_file(src: Path, dst: Path) -> None:
    put(dst, Path(src).read_bytes())


def link_or_copy(src: Path, dst: Path) -> None:
    if dst.exists():
        dst.unlink()
    try:
        os.link(src, dst)
    except OSError:
        shutil.copyfile(src, dst)


# ---------------------------------------------------------------- Mod Forge
def forge_exe_version_ok(exe: Path, version: str) -> bool:
    return version.encode("utf-16-le") in exe.read_bytes()


def _tgz_with_prev_native(prev_tgz: Path) -> tuple:
    """(previous tarball bytes, this tree's sources packed with the previous tarball's native binary)"""
    old = prev_tgz.read_bytes()
    with tarfile.open(fileobj=io.BytesIO(old)) as t:
        native = [m for m in t.getmembers() if m.name.endswith("/linux/nioh3-mod-forge")]
        if not native:
            raise SystemExit("REFUSED Linux Mod Forge reuse: previous tarball has no native binary")
        nb = t.extractfile(native[0]).read()
    fiz = full_zip_module()
    with tempfile.TemporaryDirectory() as td:
        p = Path(td) / "nioh3-mod-forge"
        p.write_bytes(nb)
        saved = fiz.linux_native_forge
        fiz.linux_native_forge = lambda: p
        try:
            new = fiz.build_linux_mod_forge_tarball()
        finally:
            fiz.linux_native_forge = saved
    return old, new


def linux_tgz_reuse_proof(prev_tgz: Path) -> str:
    """rebuild the tarball from this tree with the previous native binary; must equal the previous tarball byte for byte"""
    old, new = _tgz_with_prev_native(prev_tgz)
    if sha(new) != sha(old):
        raise SystemExit("REFUSED Linux Mod Forge reuse: this tree's sources + the previous native binary do not rebuild the "
                         f"previous tarball ({sha(new)[:12]} != {sha(old)[:12]}); a packed source changed: run the Linux CI")
    return sha(old)


def linux_tgz_local_standin(prev_tgz: Path) -> bytes:
    """BENCH ONLY (release.py --bench, which never publishes): a Linux Mod Forge tarball from this tree's sources + the previous
    release's native binary, standing in for the Linux CI build when no --linux-ci-ref is given. Never shippable: the native binary
    is not built from this tree. Timings label it "local stand-in"."""
    return _tgz_with_prev_native(prev_tgz)[1]


# ---------------------------------------------------------------- setups
def build_setups(full_zip: Path, out: Path, python: str = "", incremental=True, linux_zip: Path = None) -> dict:
    """Setup exe (PyInstaller) and Linux pyz in parallel; each runs its own clean-folder launch gate"""
    def exe():
        cmd = ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(ROOT / "tools/setup/build-setup.ps1"),
               "-Zip", str(full_zip)]
        if python:
            cmd += ["-Python", python]
        if incremental:
            cmd += ["-Incremental"]
        r = subprocess.run(cmd, capture_output=True, text=True, stdin=subprocess.DEVNULL)
        if r.returncode:
            raise SystemExit("Setup exe build failed:\n" + (r.stdout + r.stderr)[-2000:])
        put_file(ROOT / "tools/setup/dist/Nioh3-Setup.exe", out / "Nioh3-Setup.exe")
        return "Nioh3-Setup.exe"

    def pyz():
        if (out / "Nioh3-Setup-Linux.pyz").exists():
            (out / "Nioh3-Setup-Linux.pyz").unlink()
        r = subprocess.run([sys.executable, "-I", str(ROOT / "tools/setup/build_linux.py"), str(linux_zip or full_zip),
                            str(out / "Nioh3-Setup-Linux.pyz")], capture_output=True, text=True, stdin=subprocess.DEVNULL)
        if r.returncode:
            raise SystemExit("Setup pyz build failed:\n" + (r.stdout + r.stderr)[-2000:])
        return "Nioh3-Setup-Linux.pyz"
    with ThreadPoolExecutor(2) as ex:
        names = [f.result() for f in [ex.submit(exe), ex.submit(pyz)]]
    return {n: sha_file(out / n) for n in names}


# ---------------------------------------------------------------- stage
def stage(prev: Path, prev_version: str, version: str, out: Path, rebuilt: set, forge_exe=None, linux_forge="reuse",
          python="", log=print, prev_sums=None, setups=True, updater_exe=None) -> dict:
    """returns a report dict; writes out/ incl. SHA256SUMS.txt"""
    t0 = time.time()
    if tuple(map(int, version.split("."))) <= tuple(map(int, prev_version.split("."))):
        raise SystemExit(f"REFUSED: version {version} is not higher than the previous release {prev_version}")
    if out.resolve() == prev.resolve():
        raise SystemExit("--out must not be the previous release's folder")
    if out.exists():
        shutil.rmtree(out)  # removes links, never their targets
    out.mkdir(parents=True)
    sl = load_layout()
    sources = {k: Path(v) for k, v in sl.SOURCES.items()}
    prev_sums = prev_sums or read_sums((prev / "SHA256SUMS.txt").read_text(encoding="utf-8"))
    if not forge_exe:
        raise SystemExit(f"REFUSED: --forge-exe is required: {FORGE_EXE} is rebuilt for every release (launcher\\shrine\\build.ps1 "
                         "-Verify), never taken from the previous release")
    app = load_layout().forge_app
    reuse_forge = str(forge_exe) == "reuse"
    if not reuse_forge:
        if app.new():
            if app.sha(app.built(app.WINDOWS)) != sha_file(Path(forge_exe)):
                raise SystemExit(f"REFUSED: {forge_exe} is not the {FORGE_EXE} that release/forge_app.py built")
            if linux_forge == "reuse":
                raise SystemExit(f"REFUSED: the new Linux Mod Forge is built for every release (--linux-forge {LINUX_TGZ})")
            more = app.unrecorded((prev / LINUX_TGZ).read_bytes()) if (prev / LINUX_TGZ).is_file() else []
            if more:
                raise SystemExit(f"REFUSED: the installer would leave {len(more)} files of the last old Linux Mod Forge behind ({more[0][1]} ...): run "
                                 f"py -I release/forge_app.py record {prev / LINUX_TGZ} and build again")
        if not forge_exe_version_ok(Path(forge_exe), version):
            raise SystemExit(f"REFUSED: {forge_exe} does not carry ForgeAppVersion {version}")
    linux_tgz = None
    if app.new() and reuse_forge:  # an update of single mods: both programs stay the previous release's, byte for byte
        for n in (FORGE_EXE, LINUX_TGZ, app.LINUX):
            if not (prev / n).is_file() or sha_file(prev / n) != prev_sums.get(n):
                raise SystemExit(f"REFUSED Mod Forge reuse: {prev / n} is missing or not the one in the previous SHA256SUMS.txt")
        linux_tgz = prev / LINUX_TGZ
    elif linux_forge == "reuse":
        linux_forge_sha = linux_tgz_reuse_proof(prev / LINUX_TGZ)
        if linux_forge_sha != prev_sums.get(LINUX_TGZ):
            raise SystemExit("REFUSED Linux Mod Forge reuse: previous tarball does not match the previous SHA256SUMS.txt")
    else:
        linux_tgz = Path(linux_forge)
    report = dict(zips={}, flat_new=[], flat_reused=[], setups="")
    members = {}  # member name -> (sha, bytes or None when reused)
    dropped = set()  # previous members the layout retired / relocated (their flat assets go too)
    zips_changed = {}
    for kind in ("combined", app.MANUAL):
        oz = app.released_manual_zip(prev, prev_version) if kind == app.MANUAL else prev / f"Nioh3-{prev_version}-{kind}.zip"
        nz = out / f"Nioh3-{version}-{kind}.zip"
        new_members, why = {}, {}
        with zipfile.ZipFile(oz) as z:
            old_sums = read_sums(z.read("SHA256SUMS.txt").decode("utf-8"))
            add, drop = layout_delta(kind, [i.filename for i in z.infolist() if not i.is_dir() and i.filename != "SHA256SUMS.txt"],
                                     sl, sources, rebuilt, app.replaced_by_setup(prev_version))
            dropped |= drop
            if app.new():  # Linux has a zip of its own
                drop = drop | ({LINUX_TGZ} & set(z.namelist()))
            elif LINUX_TGZ not in z.namelist():  # the release before had the new app
                add[LINUX_TGZ] = linux_tgz.read_bytes()
            for zi in z.infolist():
                n = zi.filename
                if zi.is_dir() or n == "SHA256SUMS.txt" or n in drop:
                    continue
                nb, w = decide(n, z.read(n) if (n.endswith(TEXT) or n in (FORGE_EXE, LINUX_TGZ, "Nioh3Updater.exe") or
                                                 (n in sources and module_of(sources[n]) in rebuilt)) else b"",
                               sources, rebuilt, forge_exe, linux_tgz, updater_exe)
                if nb is not None:
                    new_members[n], why[n] = nb, w
        if new_members or add or drop:
            sums = write_zip_incremental(oz, nz, new_members, add=add, drop=drop)
            zips_changed[kind] = True
        else:
            link_or_copy(oz, nz)
            sums = old_sums
            zips_changed[kind] = False
        for n, h in sums.items():
            members[n] = (h, new_members.get(n, add.get(n)))
        report["zips"][kind] = {**{n: why[n] for n in new_members}, **{n: "layout: added" for n in add},
                                **{n: "Linux has its own zip" if n == LINUX_TGZ else "layout: retired / relocated" for n in drop}}
        log(f"{nz.name}: {len(sums)} members, {len(new_members)} new" + (f" ({', '.join(sorted(new_members))})" if new_members else
                                                                         "" if add or drop else " (previous zip, byte for byte)")
            + (f"; layout: +{len(add)} ({', '.join(sorted(add))})" if add else "") + (f", -{len(drop)} ({', '.join(sorted(drop))})" if drop else ""))
    zips = [(out / f"Nioh3-{version}-combined.zip", False), (out / app.manual_zip(version), True)]
    lz = out / app.linux_zip(version)
    if app.new():
        fiz, full = full_zip_module(), zips[1][0]
        with zipfile.ZipFile(full) as z:
            swap = {"INSTALL.txt": shipped_eol(fiz.install_txt(linux=True).encode(), z.read("INSTALL.txt"))} if "INSTALL.txt" in z.namelist() else {}
        log(f"{lz.name}: {len(write_zip_incremental(full, lz, swap, add={LINUX_TGZ: linux_tgz.read_bytes()}, drop={FORGE_EXE}))} members")
        zips.append((lz, True))
    audit(zips, sl)
    for path, _ in zips:
        with zipfile.ZipFile(path) as z:
            bad = app.zip_problems(path, z.namelist())
        if bad:
            raise SystemExit(f"REFUSED {path.name}: " + "; ".join(bad))
    flat = {sl.asset_name(n): n for n in members}
    flat.update({legacy: n for legacy, n in LEGACY_FLAT})
    gone_flat = {sl.asset_name(n) for n in dropped} - set(flat) | {n for n in sl.layout.RETIRED if "/" not in n}  # those and the ones another mod took the place of (both would load); e.g. Nioh3DarkRealm.dll (PlayerLog's assets keep their names)
    new_flat = [a for a in sorted({sl.asset_name(n) for n in sources}) if a not in prev_sums]
    lines = {}
    renamed = lambda pn: pn.replace(prev_version, version).replace(f"-{app.OLD_MANUAL}.zip", f"-{app.MANUAL}.zip")
    for pn, ph in prev_sums.items():
        nn = renamed(pn)
        dst = out / nn
        if pn in gone_flat or pn in (app.LINUX, app.linux_zip(prev_version)):  # those two: added below by the app that ships
            report.setdefault("flat_dropped", []).append(pn)
            continue
        if nn in (f"Nioh3-{version}-combined.zip", app.manual_zip(version)):
            lines[nn] = sha_file(dst)
        elif nn in SETUPS:
            continue
        elif pn in flat and flat[pn] in members:
            mh, mb = members[flat[pn]]
            if mb is None and mh == ph:
                link_or_copy(prev / pn, dst)
                report["flat_reused"].append(nn)
            else:
                if mb is None:  # unchanged member but the previous flat file differs from it: take the member bytes
                    with zipfile.ZipFile(app.released_manual_zip(prev, prev_version)) as z:
                        mb = z.read(flat[pn])
                put(dst, mb)
                report["flat_new"].append(nn)
            lines[nn] = mh
        elif pn == FORGE_EXE:
            if reuse_forge:
                link_or_copy(prev / pn, dst)
                lines[nn] = ph
                report["flat_reused"].append(nn)
            else:
                put_file(forge_exe, dst)
                lines[nn] = sha_file(dst)
                report["flat_new"].append(nn)
        elif pn == LINUX_TGZ and linux_tgz:
            put_file(linux_tgz, dst)
            lines[nn] = sha_file(dst)
            report["flat_reused" if reuse_forge else "flat_new"].append(nn)
        else:
            src = text_source(pn, {}) if pn.endswith(TEXT) else None
            if src is None and pn.endswith(TEXT) and (ROOT / "tools" / pn).is_file():
                src = ROOT / "tools" / pn
            ob = (prev / pn).read_bytes() if src is not None else b""
            nb = app.text(pn, src.read_bytes()) if src is not None else b""
            if src is not None and not same_text(nb, ob):
                put(dst, shipped_eol(nb, ob))
                lines[nn] = sha_file(dst)
                report["flat_new"].append(nn)
            else:
                link_or_copy(prev / pn, dst)
                lines[nn] = ph
                report["flat_reused"].append(nn)
    for a in new_flat:  # a layout member with no previous flat asset (the updater downloads it by this name)
        n = flat.get(a)
        if n not in members or members[n][1] is None:
            raise SystemExit(f"new flat asset {a}: no new member bytes for it")
        put(out / a, members[n][1])
        lines[a] = members[n][0]
        report["flat_new"].append(a)
    if app.new():  # the file the new Mod Forge for Linux updates itself from
        put_file(prev / app.LINUX if reuse_forge else app.built(app.LINUX), out / app.LINUX)
        lines[app.LINUX] = sha_file(out / app.LINUX)
        lines[lz.name] = sha_file(lz)
        report["flat_reused" if reuse_forge else "flat_new"].append(app.LINUX)
        report["flat_new"].append(lz.name)
        new_flat += [app.LINUX, lz.name]
    if setups:
        if zips_changed[app.MANUAL]:
            t1 = time.time()
            lines.update(build_setups(out / app.manual_zip(version), out, python, linux_zip=lz if app.new() else None))
            report["setups"] = f"rebuilt in {time.time() - t1:.0f} s"
        else:
            for n in SETUPS:
                link_or_copy(prev / n, out / n)
                lines[n] = prev_sums[n]
            report["setups"] = "previous (manual-setup zip unchanged)"
    order = [renamed(pn) for pn in prev_sums if pn not in gone_flat and pn not in (app.LINUX, app.linux_zip(prev_version))] + new_flat
    nolayout = sorted({sl.asset_name(n) for n in sources} - set(lines))
    if nolayout:
        raise SystemExit(f"layout members with no flat asset: {nolayout}")
    missing = [n for n in order if n not in lines]
    if missing and setups:
        raise SystemExit(f"assets not staged: {missing}")
    (out / "SHA256SUMS.txt").write_text("".join(f"{lines[n]}  {n}\n" for n in order if n in lines), encoding="utf-8", newline="\n")
    # Build/incrementally reuse standalone individual mod & pack ZIPs into <out>/mods/ (#226291)
    sys.path.insert(0, str(ROOT / "release"))
    import mod_packages  # noqa: E402
    prev_mods = prev / "mods" if (prev / "mods").is_dir() else None
    mp_res = mod_packages.build_from_zip(
        out / app.manual_zip(version),
        out / "mods",
        version=version,
        prev_dir=prev_mods,
        repo=ROOT,
        log=log,
    )
    mp_bad = mod_packages.check_dir(out / "mods", repo=ROOT)
    if mp_bad:
        raise SystemExit(f"REFUSED mod packages: {len(mp_bad)} problem(s)\n  " + "\n  ".join(mp_bad))
    report["mod_packages"] = {
        "rebuilt": len(mp_res["rebuilt"]),
        "reused": len(mp_res["reused"]),
    }
    report["secs"] = round(time.time() - t0, 1)
    log(f"staged {len(lines)} assets in {report['secs']} s: {len(report['flat_new'])} new flat, "
        f"{len(report['flat_reused'])} previous bytes; setups: {report['setups']}")
    return report


def main(argv=None) -> int:
    a = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    a.add_argument("--prev", required=True, type=Path)
    a.add_argument("--prev-version", required=True)
    a.add_argument("--version", required=True)
    a.add_argument("--out", required=True, type=Path)
    a.add_argument("--rebuilt", nargs="*", default=[])
    a.add_argument("--forge-exe", required=True, help="this run's Nioh3ModForge.exe (launcher\\shrine\\build.ps1 -Verify)")
    a.add_argument("--linux-forge", default="reuse")
    a.add_argument("--python", default="")
    o = a.parse_args(argv)
    stage(o.prev, o.prev_version, o.version, o.out, set(o.rebuilt), o.forge_exe, o.linux_forge, o.python)
    return 0


if __name__ == "__main__":
    sys.exit(main())
