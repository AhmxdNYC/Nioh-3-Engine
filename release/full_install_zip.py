"""Build and verify the fresh-install zip every public release must carry (human #60918, 2026-11-01).

The update-only zips of 1.7.87-1.7.90 had no dinput8.dll loader, so new players could not install (#60907).
Rule: every GitHub release has Nioh3-<ver>-full-install.zip with the loader, the installer and default settings.

  py -I release/full_install_zip.py build --asi-dir DIR --loader-zip ZIP --out FILE.zip
        DIR = the released Nioh3EngineFix/Training/BossRematch .asi (+ Nioh3Updater.exe if shipped);
        ZIP = any old full zip holding dinput8.dll + LICENSE-UltimateASILoader.txt (e.g. enginefix-1.7.61);
        ini/tsv/installer files come from this checkout (use the release branch's worktree).
  py -I release/full_install_zip.py check FILE.zip       exit 1 unless the zip is installable from scratch
  py -I release/full_install_zip.py check-tag v1.7.91    downloads the release's assets via gh, same check;
                                                         run it after `gh release create` and before announcing.
"""
import gzip
import hashlib
import io
import os
import pathlib
import subprocess
import sys
import tarfile
import tempfile
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = "AhmxdNYC/Nioh-3-Engine"
REQUIRED = ("dinput8.dll", "LICENSE-UltimateASILoader.txt", "Nioh3EngineFix.asi", "Nioh3Training.asi",
            "Nioh3BossRematch.asi", "Nioh3CamKiProbe.asi", "Nioh3EngineFix.ini", "Nioh3Training.ini",
            "Nioh3BossRematch.ini", "Nioh3CamKiProbe.ini",
            "install_mod.py", "Install-Mod.cmd", "install-mod.sh", "INSTALL.txt", "SHA256SUMS.txt")
REPO_FILES = {
    "mod/Nioh3EngineFix/Nioh3EngineFix.ini": None, "mod/Nioh3BossRematch/Nioh3BossRematch.ini": None,
    "mod/Nioh3Training/Nioh3Training.ini": None,
    "mod/Nioh3CamKiProbe/Nioh3CamKiProbe.ini": None,
}
RELEASE_FILES = ("Nioh3 Mod Website.url", "install_mod.py", "Install-Mod.cmd", "install-mod.sh", "USER_GUIDE.md", "FIRST_TIME_INSTALL.md",
                 "Restore Vanilla Game.cmd", "Put the mod back.cmd", "restore-vanilla.sh", "put-mod-back.sh")
INSTALL_TXT = """Nioh 3 mods - FRESH INSTALL (first time)

This zip has everything: the mods (.asi), their settings (.ini/.tsv) and dinput8.dll
(Ultimate ASI Loader by ThirteenAG, MIT - it loads the .asi files; without it nothing loads).

Windows, easiest:
  1. Close Nioh 3.
  2. Copy EVERY file from this zip into the Nioh 3 game folder, next to Nioh3.exe
     (Steam > Nioh 3 > Manage > Browse local files).
  3. Open Nioh3ModForge.exe to manage mods, settings, keybinds, and updates — or start the game directly.
     Mod menu: F10 (or Esc x3 / Start x3).
Windows, with the installer (Python 3 needed): Install-Mod.cmd --game-dir "<Nioh 3 folder>"
  (keeps existing .ini settings, preserves standalone dinput8.dll mods like Cancel Mod as .asi, and makes a backup;
   "Restore Vanilla Game.cmd" undoes it).

Linux / Steam Deck / ROG Ally (Proton):
  sh install-mod.sh --game-dir "<Nioh 3 folder>" --proton-prefix "<prefix>"   (or run python3 Nioh3-Setup-Linux.pyz)
  Mod manager: Nioh3ModForge/linux/shrine.sh (extracted from Nioh3-Mod-Forge-Linux.tar.gz).
  and set the Steam launch option:  WINEDLLOVERRIDES="dinput8=n,b" %command%

Already installed? Update from Nioh3ModForge.exe, the in-game Update page, or Nioh3Updater.exe.
Do not combine with Lyall's Nioh3Fix (both patch the same code).
"""


# Self-contained native Linux build (Python + Tk bundled, PyInstaller onefile ELF) made on ubuntu by
# .github/workflows/linux-forge-native.yml. Fetch it before packing:
#   gh run download -R AhmxdNYC/Nioh-3-Engine -n nioh3-mod-forge-linux-x86_64 -D release/dist/mod-forge/linux-native
LINUX_NATIVE_NAME = "nioh3-mod-forge"
LINUX_NATIVE_DEFAULT = ROOT / "release" / "dist" / "mod-forge" / "linux-native" / LINUX_NATIVE_NAME


def linux_native_forge() -> "pathlib.Path | None":
    """The native Linux Mod Forge binary to ship (env NIOH3_FORGE_LINUX_NATIVE overrides), if it is a real ELF."""
    cand = pathlib.Path(os.environ.get("NIOH3_FORGE_LINUX_NATIVE") or LINUX_NATIVE_DEFAULT)
    try:
        with open(cand, "rb") as fh:
            return cand if fh.read(4) == b"\x7fELF" else None
    except OSError:
        return None


def build_linux_mod_forge_tarball() -> bytes:
    """Build deterministic Nioh3-Mod-Forge-Linux.tar.gz bytes from launcher/shrine/ (+ the native build if present)."""
    src_root = ROOT / "launcher" / "shrine"
    if not (src_root / "linux" / "shrine_tk.py").is_file():
        return b""
    # Audit M4: the Linux Forge's catalog.json must be the game's catalog (mod/settings/generate_catalog.py writes it).
    game_catalog = ROOT / "mod" / "settings" / "catalog.json"
    if game_catalog.is_file() and game_catalog.read_bytes() != (src_root / "catalog.json").read_bytes():
        raise SystemExit("launcher/shrine/catalog.json differs from mod/settings/catalog.json; "
                         "run: py -I mod/settings/generate_catalog.py")
    files_to_pack = [
        ("rules.json", "Nioh3-Mod-Forge-Linux/rules.json"),
        ("catalog.json", "Nioh3-Mod-Forge-Linux/catalog.json"),
        ("clash.py", "Nioh3-Mod-Forge-Linux/clash.py"),
        ("modcoexist.py", "Nioh3-Mod-Forge-Linux/modcoexist.py"),
        ("linux/shrine_lib.py", "Nioh3-Mod-Forge-Linux/linux/shrine_lib.py"),
        ("linux/rdb_skins.py", "Nioh3-Mod-Forge-Linux/linux/rdb_skins.py"),
        ("linux/shrine_settings.py", "Nioh3-Mod-Forge-Linux/linux/shrine_settings.py"),
        ("linux/shrine_keybinds.py", "Nioh3-Mod-Forge-Linux/linux/shrine_keybinds.py"),
        ("linux/shrine_launch.py", "Nioh3-Mod-Forge-Linux/linux/shrine_launch.py"),
        ("linux/shrine_report.py", "Nioh3-Mod-Forge-Linux/linux/shrine_report.py"),
        ("linux/report_index.py", "Nioh3-Mod-Forge-Linux/linux/report_index.py"),
        ("linux/area_rules.py", "Nioh3-Mod-Forge-Linux/linux/area_rules.py"),
        ("linux/shrine_tk.py", "Nioh3-Mod-Forge-Linux/linux/shrine_tk.py"),
        ("linux/shrine_web.py", "Nioh3-Mod-Forge-Linux/linux/shrine_web.py"),
        ("linux/shrine.sh", "Nioh3-Mod-Forge-Linux/linux/shrine.sh"),
        ("linux/shrine.desktop", "Nioh3-Mod-Forge-Linux/linux/shrine.desktop"),
        ("linux/test_shrine.py", "Nioh3-Mod-Forge-Linux/linux/test_shrine.py"),
        ("linux/README.md", "Nioh3-Mod-Forge-Linux/linux/README.md"),
    ]
    native = linux_native_forge()
    if native is not None:
        files_to_pack.append((native, "Nioh3-Mod-Forge-Linux/linux/" + LINUX_NATIVE_NAME))
    buf = io.BytesIO()
    with gzip.GzipFile(filename="", mode="wb", fileobj=buf, mtime=0) as gz:
        with tarfile.open(fileobj=gz, mode="w") as tf:
            for rel, arc in files_to_pack:
                p = rel if isinstance(rel, pathlib.Path) else src_root / rel
                if not p.is_file():
                    continue
                data = p.read_bytes()
                info = tarfile.TarInfo(name=arc)
                info.size = len(data)
                info.mtime = 0
                info.mode = 0o755 if (arc.endswith((".sh", ".desktop", "/" + LINUX_NATIVE_NAME))
                                      or arc.endswith(("shrine_tk.py", "shrine_web.py"))) else 0o644
                tf.addfile(info, io.BytesIO(data))
    return buf.getvalue()


def sha(data):
    return hashlib.sha256(data).hexdigest()


def refuse_stale_soul_cores(data):
    """Same soul-core gate as tools/updater/updater.py publish_gate: Nioh3SoulCores.dll must carry the forms (S25)."""
    sys.path.insert(0, str(ROOT / "tools" / "updater"))
    from updater import soul_cores_module
    soul_cores_module(data)


def build(asi_dir, loader_zip, out):
    files = {}
    for name in ("Nioh3EngineFix.asi", "Nioh3Training.asi", "Nioh3BossRematch.asi", "Nioh3CamKiProbe.asi"):
        p = asi_dir / name
        if not p.is_file():
            raise SystemExit(f"REFUSE package: missing {name}")
        files[name] = p.read_bytes()
    try:  # S25: the soul-core forms are Nioh3SoulCores.dll's (beside the ASIs, else the repo build), not Boss Rematch's
        sc = asi_dir / "Nioh3SoulCores.dll"
        refuse_stale_soul_cores(sc if sc.is_file() else ROOT / "mod" / "soulcores" / "build" / "Nioh3SoulCores.dll")
    except (ValueError, OSError) as exc:
        raise SystemExit("REFUSE package: " + str(exc)) from exc
    updater = asi_dir / "Nioh3Updater.exe"
    if updater.is_file():
        files[updater.name] = updater.read_bytes()
    for forge_cand in (asi_dir / "Nioh3ModForge.exe", ROOT / "launcher" / "shrine" / "out" / "Nioh3ModForge.exe"):
        if forge_cand.is_file():
            files["Nioh3ModForge.exe"] = forge_cand.read_bytes()
            break
    linux_forge = asi_dir / "Nioh3-Mod-Forge-Linux.tar.gz"
    if linux_forge.is_file():
        files["Nioh3-Mod-Forge-Linux.tar.gz"] = linux_forge.read_bytes()
    else:
        tgz_bytes = build_linux_mod_forge_tarball()
        if tgz_bytes:
            files["Nioh3-Mod-Forge-Linux.tar.gz"] = tgz_bytes
    with zipfile.ZipFile(loader_zip) as z:
        for name in ("dinput8.dll", "LICENSE-UltimateASILoader.txt"):
            files[name] = z.read(name)
    for rel in REPO_FILES:
        p = ROOT / rel
        files[p.name] = p.read_bytes()
    for mod in ("Nioh3BossRematch", "Nioh3Training"):
        for p in (ROOT / "mod" / mod).glob("*.tsv"):
            files[p.name] = p.read_bytes()
    for name in RELEASE_FILES:
        p = ROOT / "release" / name
        if p.exists():
            files[name] = p.read_bytes()
    upd = ROOT / "tools" / "updater" / "update-linux.sh"
    if upd.exists():
        files[upd.name] = upd.read_bytes()
    files["INSTALL.txt"] = INSTALL_TXT.encode()
    files["SHA256SUMS.txt"] = "".join(f"{sha(d)}  {n}\n" for n, d in sorted(files.items())).encode()
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for name, data in files.items():
            z.writestr(name, data)
    return check(out)


REQUIRED_LAYOUT2 = (
    "dinput8.dll", "LICENSE-UltimateASILoader.txt", "Nioh3Engine.asi", "Common/Core.dll",
    "Performance/EngineFix/Nioh3EngineFix.dll", "Performance/EngineFix/Nioh3EngineFix.ini",
    "Mods/Training/Nioh3Training.dll", "Mods/Training/Nioh3Training.ini",
    "Mods/BossRematch/Nioh3BossRematch.dll", "Mods/BossRematch/Nioh3BossRematch.ini",
    "Mods/CamKi/Nioh3CamKiProbe.dll", "Mods/CamKi/Nioh3CamKiProbe.ini",
    "Mods/SoulCores/Nioh3SoulCores.dll",
    "install_mod.py", "Install-Mod.cmd", "install-mod.sh", "INSTALL.txt", "SHA256SUMS.txt",
)


def check(path):
    with zipfile.ZipFile(path) as z:
        names = set(z.namelist())
        is_layout2 = "Nioh3Engine.asi" in names and "Common/Core.dll" in names
        missing = [n for n in (REQUIRED_LAYOUT2 if is_layout2 else REQUIRED) if n not in names]
        bad = []
        if "SHA256SUMS.txt" in names:
            for line in z.read("SHA256SUMS.txt").decode().splitlines():
                if not line.strip():
                    continue
                digest, name = line.split(maxsplit=1)
                name = name.lstrip("*").replace("\\", "/")
                if name in names and sha(z.read(name)) != digest:
                    bad.append(name)
        stale = None
        # S25: the soul-core forms are in Nioh3SoulCores.dll (layout 2 Mods/SoulCores/; a layout-1 zip carries ASIs only, and its
        # Nioh3BossRematch.asi no longer has them, so it is not checked for the marker)
        sc_name = "Mods/SoulCores/Nioh3SoulCores.dll" if is_layout2 else "Nioh3SoulCores.dll"
        if sc_name in names:
            try:
                refuse_stale_soul_cores(z.read(sc_name))
            except ValueError as exc:
                stale = str(exc)
        if is_layout2 and not stale and "Mods/SoulCores/Nioh3SoulCores.dll" in names:
            if b"Nioh3SoulCores_CcGet" not in z.read("Mods/SoulCores/Nioh3SoulCores.dll"):
                stale = "Mods/SoulCores/Nioh3SoulCores.dll missing Nioh3SoulCores_CcGet"
    if missing or bad:
        print(f"FAIL {path}: missing {missing} checksum-mismatch {bad}")
        return 1
    if stale:
        print(f"FAIL {path}: {stale}")
        return 1
    print(f"PASS {path}: fresh-install zip complete ({'layout 2, ' if is_layout2 else ''}{len(names)} files, loader + installer + settings), "
          f"sha256 {sha(pathlib.Path(path).read_bytes())[:8]}")
    return 0


def check_tag(tag):
    with tempfile.TemporaryDirectory() as d:
        r = subprocess.run(["gh", "release", "download", tag, "-R", REPO, "-p", "*full-install*.zip", "-D", d],
                           capture_output=True, text=True)
        zips = list(pathlib.Path(d).glob("*.zip"))
        if r.returncode or not zips:
            print(f"FAIL {tag}: no *full-install*.zip asset on the GitHub release (rule #60918). "
                  f"Build one with 'full_install_zip.py build' and 'gh release upload'.")
            return 1
        return check(zips[0])


def main(argv):
    if len(argv) >= 2 and argv[0] == "check":
        return check(pathlib.Path(argv[1]))
    if len(argv) >= 2 and argv[0] == "check-tag":
        return check_tag(argv[1])
    if argv[:1] == ["build"] and "--asi-dir" in argv and "--loader-zip" in argv and "--out" in argv:
        arg = lambda k: pathlib.Path(argv[argv.index(k) + 1])
        return build(arg("--asi-dir"), arg("--loader-zip"), arg("--out"))
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
