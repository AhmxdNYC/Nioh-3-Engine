"""Stage the rewrite (layout 2) package from built files: folder tree + SHA256SUMS.txt + schema 2 manifest (#197332).

py -I release/stage_layout2.py --out DIR [--zip] [--manifest VERSION NEWS BASE_URL]

Every name comes from install_mod.FILES (the installer and the updater use the same table). EngineFix, BossRematch
and Training are still built as .asi; layout 2 ships the same bytes as the module .dll (modlist.h step 1).
Refuses: a missing loader/Core/module DLL, a Soul Cores DLL without the forms, two files with one asset name.
audit() is the check of a finished package (full_install_zip.py check, tools/fastrel/package.py).
Offline only: writes DIR, publishes nothing.
"""
import argparse
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import re
import shutil
import sys
import tarfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
_spec = importlib.util.spec_from_file_location("install_mod", ROOT / "release" / "install_mod.py")
layout = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(layout)

_spec = importlib.util.spec_from_file_location("gen_modules", ROOT / "release" / "gen_modules.py")
gen_modules = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(gen_modules)

sys.path.insert(0, str(ROOT / "release"))
import forge_app  # noqa: E402

M = ROOT / "mod"
# Built file -> where it comes from in the repo (after each module's build.bat): the loader, then every module by its manifest.ini
# (+ ship.ini, gen_modules.py). What may ship is install_mod.FILES: gate() refuses a file that is not in it.
SOURCES = {
    "Nioh3Engine.asi": M / "n3engine/bin/Nioh3Engine.asi",
    "Common/Core.dll": M / "n3engine/bin/Common/Core.dll",
    **gen_modules.sources(ROOT),
}
R = ROOT / "release"
OPTIONAL = {  # shipped when present (built elsewhere or added by the release flow)
    "dinput8.dll": None, "Nioh3Engine.ini": None, "Nioh3Updater.exe": ROOT / "tools/updater/dist/Nioh3Updater.exe",
    "Nioh3ModForge.exe": forge_app.windows_exe(),
    "Nioh3-Mod-Forge-Linux.tar.gz": None if forge_app.new() else ROOT / "release/dist/mod-forge/Nioh3-Mod-Forge-Linux.tar.gz",
    "SaveSlots-after-exit.pyz": ROOT / "tools/saves/dist/SaveSlots-after-exit.pyz",
    "Nioh3 Mod Website.url": R / "Nioh3 Mod Website.url", "Restore Vanilla Game.cmd": R / "Restore Vanilla Game.cmd",
    "Put the mod back.cmd": R / "Put the mod back.cmd", "restore-vanilla.sh": R / "restore-vanilla.sh",
    "put-mod-back.sh": R / "put-mod-back.sh",
}
SOULCORE_MARKER = b"SoulCoreForms"
CROUCHCANCEL_MARKER = b"Crouch cancel%s"  # crouch_cancel.h: the trainer panel's title


def asset_name(rel):
    """GitHub release assets are flat: the file's own name, with manifest.ini prefixed by its module folder and a file in a
    folder of a module (Mods/X/helpers/a.pyz) by that folder."""
    for mod, names in layout.MODULE_DATA.items():
        for n in names:
            if "/" in n and rel == layout.module_path(mod, n):
                return n.replace("/", "-")
    parts = rel.rsplit("/", 2)
    if parts[-1] == "manifest.ini" and len(parts) >= 2:
        return f"{parts[-2]}-manifest.ini"
    return parts[-1]


def gate(files):
    """Refuse an incomplete or stale layout-2 package. files: rel -> Path."""
    unknown = sorted(set(files) - set(layout.FILES))
    if unknown:
        raise ValueError("package refused, not in install_mod.FILES: " + ", ".join(unknown))
    missing = [rel for rel in SOURCES if rel not in files or not Path(files[rel]).is_file()]
    if missing:
        raise ValueError("package refused, missing: " + ", ".join(missing))
    # S25: the soul-core forms live in Nioh3SoulCores.dll (Boss Rematch no longer has them)
    sc = Path(files["Mods/SoulCores/Nioh3SoulCores.dll"]).read_bytes()
    if SOULCORE_MARKER not in sc:
        raise ValueError("package refused: Nioh3SoulCores.dll has no SoulCoreForms (stale build, soul cores missing)")
    if CROUCHCANCEL_MARKER not in sc:
        raise ValueError("package refused: Nioh3SoulCores.dll has no crouch cancel trainer (stale build, crouch cancel missing)")
    seen = {}
    for rel in files:
        a = asset_name(rel)
        if a.lower() in seen:
            raise ValueError(f"package refused: {rel} and {seen[a.lower()]} share the asset name {a}")
        seen[a.lower()] = rel


# What an installer zip holds beside install_mod.FILES: read by a person or run once, never installed.
INSTALLER = {
    **{n: R / n for n in ("install_mod.py", "engine_layout.py", "Install-Mod.cmd", "install-mod.sh", "USER_GUIDE.md", "FIRST_TIME_INSTALL.md")},
    "update-linux.sh": ROOT / "tools/updater/update-linux.sh", "LICENSE-UltimateASILoader.txt": None, "INSTALL.txt": None, "SHA256SUMS.txt": None,
}
NOT_FOR_PLAYERS = re.compile(r"(^|/)(tests?|golden|dumps?|__pycache__)/|(^|/)test_|_tests?\.|_harness\.|\.(pdb|dmp|dump|map|obj|lib|exp|ilk|log|bak|tmp|pyc)$", re.I)
ARCHIVES = (".tar.gz", ".pyz", ".zip")


def _rules():
    """tools/fastrel/tests/test_rules.py: the same private-data matchers the commit check uses"""
    spec = importlib.util.spec_from_file_location("test_rules", ROOT / "tools/fastrel/tests/test_rules.py")
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def _strings(data):
    """the readable text of a binary, 8-bit and UTF-16, one piece per line"""
    return "\n".join([s.decode("latin-1") for s in re.findall(rb"[\x20-\x7e]{6,}", data)]
                     + [s.decode("utf-16-le") for s in re.findall(rb"(?:[\x20-\x7e]\x00){6,}", data)])


def _inside(name, data):
    """the files in an archive member, [] for any other"""
    if name.endswith(".tar.gz"):
        with tarfile.open(fileobj=io.BytesIO(data)) as t:
            return [(f"{name}!{m.name}", t.extractfile(m).read()) for m in t.getmembers() if m.isfile()]
    if name.endswith(ARCHIVES):
        with zipfile.ZipFile(io.BytesIO(data)) as z:
            return [(f"{name}!{n}", z.read(n)) for n in z.namelist() if not n.endswith("/")]
    return []


def audit(files, player_inis=True):
    """A finished package against the manifests. files: name -> bytes, SHA256SUMS.txt left out or in. player_inis: False for the update zip,
    which leaves the settings files out. Returns what is wrong, [] = nothing."""
    bad = []
    want = {n for n in SOURCES if player_inis or not layout.is_player_ini(n)}
    bad += [f"missing: {n}" for n in sorted(want - set(files))]
    bad += [f"belongs to no module and no installer list: {n}" for n in sorted(set(files) - set(layout.FILES) - set(INSTALLER))]
    if not player_inis:
        bad += [f"a settings file in the update zip: {n}" for n in sorted(files) if layout.is_player_ini(n)]
    old = set(layout.RETIRED) | set(layout.RELOCATED) | set(layout.LEGACY)
    bad += [f"left from an old layout: {n}" for n in sorted(set(files) & old)]
    owner = {}
    for m in gen_modules.modules(ROOT):
        for n in m.files():
            if owner.setdefault(asset_name(n).lower(), m.name) != m.name:
                bad.append(f"{asset_name(n)} belongs to {owner[asset_name(n).lower()]} and {m.name}")
        man = f"{m.folder}/manifest.ini"
        if man in files and files[man].replace(b"\r", b"") != (m.src / "manifest.ini").read_bytes().replace(b"\r", b""):
            bad.append(f"{man} is not this source tree's manifest")
    rules = _rules()
    who = rules.me()
    todo = sorted(files.items())
    while todo:
        name, data = todo.pop(0)
        todo += _inside(name, data)
        if NOT_FOR_PLAYERS.search(name):
            bad.append(f"a test, dump or build file: {name}")
        text = bool(rules.TEXT.search(name)) or b"\0" not in data[:4096]
        for n, what in rules.private_hits(name if text else "binary", data.decode("utf-8", "replace") if text else _strings(data), who):
            if text or what != "a mail address":  # in a binary: a library's licence text
                bad.append(f"{name}{f':{n}' if text else ''} has {what}")
    return list(dict.fromkeys(bad))


def collect(loader=None, sources=None):
    files = dict(sources or SOURCES)
    for rel, path in OPTIONAL.items():
        if rel == "dinput8.dll":
            path = loader
        if path is not None and Path(path).is_file():
            files[rel] = path
    gate(files)
    return files


def stage(out, files):
    out = Path(out)
    if out.exists() and any(out.iterdir()):
        raise ValueError(f"refusing to stage into a folder that is not empty: {out}")
    sums = {}
    for rel, src in sorted(files.items()):
        dst = out / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dst)
        sums[rel] = hashlib.sha256(dst.read_bytes()).hexdigest()
    (out / "SHA256SUMS.txt").write_text("".join(f"{h}  {rel}\n" for rel, h in sorted(sums.items())), encoding="utf-8")
    return sums


def manifest(sums, version, news, base_url):
    """Schema 2 manifest for the updater: one entry per file the updater may write (never Nioh3Updater.exe)."""
    base = base_url.rstrip("/") + "/"
    files = [{"name": rel, "sha256": h, "url": base + asset_name(rel)}
             for rel, h in sorted(sums.items()) if rel != "Nioh3Updater.exe"]
    return {"schema": 2, "version": version, "news": news, "files": files}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--loader", type=Path, help="dinput8.dll ASI loader to ship (must be the build pinned in asi_loader.py)")
    ap.add_argument("--zip", action="store_true", help="also write OUT.zip (folder paths kept) and check it")
    ap.add_argument("--manifest", nargs=3, metavar=("VERSION", "NEWS", "BASE_URL"))
    args = ap.parse_args(argv)
    try:
        if args.loader:  # only the pinned build goes out (asi_loader.py)
            spec = importlib.util.spec_from_file_location("asi_loader", ROOT / "release" / "asi_loader.py")
            pin = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(pin)
            pin.checked(args.loader.read_bytes(), args.loader)
        files = collect(args.loader)
        sums = stage(args.out, files)
    except ValueError as e:
        print(f"REFUSE {e}", file=sys.stderr)
        return 1
    if args.zip:
        target = args.out.with_suffix(".zip")
        with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as z:
            for rel in sorted(sums):
                z.write(args.out / rel, rel)
            z.write(args.out / "SHA256SUMS.txt", "SHA256SUMS.txt")
        with zipfile.ZipFile(target) as z:
            assert z.testzip() is None
            for rel, h in sums.items():
                assert hashlib.sha256(z.read(rel)).hexdigest() == h, rel
        print(f"zip {target} sha256 {hashlib.sha256(target.read_bytes()).hexdigest()}")
    if args.manifest:
        m = manifest(sums, *args.manifest)
        (args.out.parent / (args.out.name + "-stable3.json")).write_text(json.dumps(m, indent=2) + "\n", encoding="utf-8")
    print(f"PASS layout 2: {len(sums)} files staged in {args.out}, SoulCoreForms in Nioh3SoulCores.dll, asset names unique")
    return 0


if __name__ == "__main__":
    sys.exit(main())
