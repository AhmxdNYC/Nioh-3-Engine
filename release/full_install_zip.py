"""Build and verify the fresh-install zip every public release must carry (human #60918, 2026-11-01).

The update-only zips of 1.7.87-1.7.90 had no dinput8.dll loader, so new players could not install (#60907).
Rule: every GitHub release has Nioh3-<ver>-manual-setup.zip (up to 2.0.30: -full-install.zip, forge_app.py) with the loader, the installer and default settings.

  py -I release/full_install_zip.py build --prev ZIP --out FILE.zip
        from scratch: every module this tree has built (stage_layout2.SOURCES, made from the manifests), Mod Forge and the
        installer files. ZIP = that zip of a release: Nioh3Updater.exe / SaveSlots when
        this tree did not build them. With the new Mod Forge (forge_app.py) that zip is for Windows, and the one for Linux
        (...-linux.zip) is written beside it. Offline; a release itself is packed by tools/fastrel/package.py.
  py -I release/full_install_zip.py check FILE.zip       exit 1 unless the zip is installable from scratch and holds exactly
                                                         what the manifests say (stage_layout2.audit)
  py -I release/full_install_zip.py check-tag v2.0.28    downloads the release's assets via gh, same check;
                                                         run it after publishing, from that release's source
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
sys.path.insert(0, str(ROOT / "release"))
import forge_app  # noqa: E402
REPO = "AhmxdNYC/Nioh-3-Engine-Mod-Forge"
INSTALL_TXT = """Nioh 3 mods - FRESH INSTALL (first time)

This zip has everything: the mods (folders Mods, Performance and Common), their settings, and dinput8.dll
(Ultimate ASI Loader by ThirteenAG, MIT - it loads Nioh3Engine.asi, which loads the mods; without it nothing loads).

Windows, easiest:
  1. Close Nioh 3.
  2. Copy EVERY file and folder from this zip into the Nioh 3 game folder, next to Nioh3.exe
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
_LINUX = INSTALL_TXT[INSTALL_TXT.index("Linux / Steam Deck"):INSTALL_TXT.index("Already installed?")]
_WINDOWS = INSTALL_TXT[INSTALL_TXT.index("Windows, easiest:"):INSTALL_TXT.index("Linux / Steam Deck")]


def install_txt(linux=False) -> str:
    """INSTALL.txt. The new Mod Forge has a zip for each system, and each says how to install on its own."""
    if not forge_app.new():
        return INSTALL_TXT
    if linux:
        return INSTALL_TXT.replace(_WINDOWS, "").replace("Update from Nioh3ModForge.exe, the in-game Update page, or Nioh3Updater.exe.",
                                                         "Update from Mod Forge, or with a newer Nioh3-Setup-Linux.pyz.")
    return INSTALL_TXT.replace(_LINUX, "Linux / Steam Deck / ROG Ally (Proton): this zip has no Mod Forge for Linux. Take the zip of the same release that\n"
                                       "  ends in -linux.zip, or run python3 Nioh3-Setup-Linux.pyz.\n\n")


# Self-contained native Linux build (Python + Tk bundled, PyInstaller onefile ELF) made on ubuntu by
# .github/workflows/linux-forge-native.yml. Fetch it before packing:
#   gh run download -R AhmxdNYC/Nioh-3-Engine-Mod-Forge -n nioh3-mod-forge-linux-x86_64 -D release/dist/mod-forge/linux-native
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


def old_linux_files() -> list:
    """(source file, name in the archive) of the old Linux app, without its native build."""
    import gen_modules
    src_root = ROOT / "launcher" / "shrine"
    shipped = ROOT / "release" / "dist" / "mod-forge" / "shipped_mods.py"  # what we ship, from the mods' manifests of now
    gen_modules.write_forge("py", shipped)
    return [(p if isinstance(p, pathlib.Path) else src_root / p, name) for p, name in (
        ("rules.json", "Nioh3-Mod-Forge-Linux/rules.json"),
        (ROOT / "mod" / "settings" / "catalog.json", "Nioh3-Mod-Forge-Linux/catalog.json"),
        ("clash.py", "Nioh3-Mod-Forge-Linux/clash.py"),
        ("modcoexist.py", "Nioh3-Mod-Forge-Linux/modcoexist.py"),
        ("linux/shrine_lib.py", "Nioh3-Mod-Forge-Linux/linux/shrine_lib.py"),
        ("linux/rdb_skins.py", "Nioh3-Mod-Forge-Linux/linux/rdb_skins.py"),
        ("linux/trial_files.py", "Nioh3-Mod-Forge-Linux/linux/trial_files.py"),
        ("linux/outfit_overlay.py", "Nioh3-Mod-Forge-Linux/linux/outfit_overlay.py"),
        ("linux/outfit_origin.py", "Nioh3-Mod-Forge-Linux/linux/outfit_origin.py"),
        ("linux/forge_layout.py", "Nioh3-Mod-Forge-Linux/linux/forge_layout.py"),
        ("linux/mod_catalog.py", "Nioh3-Mod-Forge-Linux/linux/mod_catalog.py"),
        (shipped, "Nioh3-Mod-Forge-Linux/linux/shipped_mods.py"),
        (ROOT / "release" / "engine_layout.py", "Nioh3-Mod-Forge-Linux/linux/engine_layout.py"),
        ("linux/shrine_settings.py", "Nioh3-Mod-Forge-Linux/linux/shrine_settings.py"),
        ("linux/shrine_keybinds.py", "Nioh3-Mod-Forge-Linux/linux/shrine_keybinds.py"),
        ("linux/shrine_launch.py", "Nioh3-Mod-Forge-Linux/linux/shrine_launch.py"),
        ("linux/ini_defaults.py", "Nioh3-Mod-Forge-Linux/linux/ini_defaults.py"),
        ("linux/shrine_notes.py", "Nioh3-Mod-Forge-Linux/linux/shrine_notes.py"),
        ("linux/shrine_prefs.py", "Nioh3-Mod-Forge-Linux/linux/shrine_prefs.py"),
        ("linux/shrine_report.py", "Nioh3-Mod-Forge-Linux/linux/shrine_report.py"),
        ("linux/report_index.py", "Nioh3-Mod-Forge-Linux/linux/report_index.py"),
        ("linux/area_rules.py", "Nioh3-Mod-Forge-Linux/linux/area_rules.py"),
        ("linux/color_list.py", "Nioh3-Mod-Forge-Linux/linux/color_list.py"),
        ("linux/shrine_tk.py", "Nioh3-Mod-Forge-Linux/linux/shrine_tk.py"),
        ("linux/shrine_web.py", "Nioh3-Mod-Forge-Linux/linux/shrine_web.py"),
        ("linux/shrine.sh", "Nioh3-Mod-Forge-Linux/linux/shrine.sh"),
        ("linux/shrine.desktop", "Nioh3-Mod-Forge-Linux/linux/shrine.desktop"),
        ("linux/README.md", "Nioh3-Mod-Forge-Linux/linux/README.md"),
    )]


def build_linux_mod_forge_tarball() -> bytes:
    """Build deterministic Nioh3-Mod-Forge-Linux.tar.gz bytes: the new app (forge_app.py), or launcher/shrine/ (+ the native build if
    present)."""
    if forge_app.new():
        return forge_app.tarball()
    src_root = ROOT / "launcher" / "shrine"
    if not (src_root / "linux" / "shrine_tk.py").is_file():
        return b""
    files_to_pack = old_linux_files()
    native = linux_native_forge()
    if native is not None:
        files_to_pack.append((native, "Nioh3-Mod-Forge-Linux/linux/" + LINUX_NATIVE_NAME))
    buf = io.BytesIO()
    with gzip.GzipFile(filename="", mode="wb", fileobj=buf, mtime=0) as gz:
        with tarfile.open(fileobj=gz, mode="w") as tf:
            for p, arc in files_to_pack:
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


def layout2():
    sys.path.insert(0, str(ROOT / "release"))
    import stage_layout2
    return stage_layout2


def build(prev, out, mod_packages_out=True):
    sl = layout2()
    files = {}
    with zipfile.ZipFile(prev) as z:
        import asi_loader  # pinned by hash, not the one from the previous zip
        for name in asi_loader.MEMBERS:
            files[name] = asi_loader.member(name)
        for name in ("Nioh3Updater.exe", "SaveSlots-after-exit.pyz"):
            if not sl.OPTIONAL[name].is_file() and name in z.namelist():
                files[name] = z.read(name)
                print(f"note: {name} is the one from {pathlib.Path(prev).name}, not built here")
    for name, src in {**sl.SOURCES, **sl.OPTIONAL, **sl.INSTALLER}.items():
        if src is not None and pathlib.Path(src).is_file():
            files[name] = pathlib.Path(src).read_bytes()
    files.update({n: forge_app.text(n, files[n]) for n in forge_app.TEXTS})
    files[forge_app.TARBALL] = build_linux_mod_forge_tarball()
    out = pathlib.Path(out)
    if not forge_app.new():
        rc = write(files, INSTALL_TXT, out)
    else:
        beside = out.with_name(out.stem.replace(f"-{forge_app.MANUAL}", "") + "-linux.zip")
        rc = (write({n: d for n, d in files.items() if n != forge_app.TARBALL}, install_txt(), out)
              | write({n: d for n, d in files.items() if n != forge_app.WINDOWS}, install_txt(linux=True), beside))
    if rc == 0 and mod_packages_out:
        import mod_packages
        mods_dir = out.parent / "mods"
        mod_packages.build_from_zip(out, mods_dir)
        bad = mod_packages.check_dir(mods_dir)
        if bad:
            print(f"FAIL {mods_dir}: {len(bad)} problem(s)\n  " + "\n  ".join(bad))
            return 1
    return rc


def write(files, install, out):
    files = {**files, "INSTALL.txt": install.encode()}
    files["SHA256SUMS.txt"] = "".join(f"{sha(d)}  {n}\n" for n, d in sorted(files.items())).encode()
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for name, data in sorted(files.items()):
            z.writestr(name, data)
    return check(out)


def check(path):
    sl = layout2()
    with zipfile.ZipFile(path) as z:
        names = [n for n in z.namelist() if not n.endswith("/")]
        files = {n: z.read(n) for n in names}
    bad = [f"twice in the zip: {n}" for n in sorted({n for n in names if names.count(n) > 1})]
    bad += [f"missing: {n}" for n in ("dinput8.dll", *([] if forge_app.new() else [forge_app.WINDOWS]), *sl.INSTALLER) if n not in files]
    bad += forge_app.zip_problems(path, files)
    sums = {}
    for line in files.get("SHA256SUMS.txt", b"").decode().splitlines():
        if line.strip():
            digest, name = line.split(maxsplit=1)
            sums[name.lstrip("*").replace("\\", "/")] = digest
    bad += [f"checksum missing or wrong: {n}" for n, d in sorted(files.items()) if n != "SHA256SUMS.txt" and sums.get(n) != sha(d)]
    bad += [f"in SHA256SUMS.txt but not in the zip: {n}" for n in sorted(set(sums) - set(files))]
    sc = files.get("Mods/SoulCores/Nioh3SoulCores.dll", b"")
    bad += [f"Nioh3SoulCores.dll has no {m.decode()} (stale build)" for m in (sl.SOULCORE_MARKER, sl.CROUCHCANCEL_MARKER) if m not in sc]
    bad += sl.audit(files)
    if bad:
        print(f"FAIL {path}: {len(bad)} problem(s)\n  " + "\n  ".join(bad))
        return 1
    print(f"PASS {path}: fresh-install zip complete ({len(names)} files, loader + installer + settings), "
          f"sha256 {sha(pathlib.Path(path).read_bytes())[:8]}")
    return 0


def check_tag(tag):
    with tempfile.TemporaryDirectory() as d:
        r = subprocess.run(["gh", "release", "download", tag, "-R", REPO, "-p", f"*-{forge_app.MANUAL}.zip", "-p", f"*{forge_app.OLD_MANUAL}*.zip", "-p", "*-linux.zip", "-D", d],
                           capture_output=True, text=True)
        zips = sorted(pathlib.Path(d).glob("*.zip"))
        if r.returncode or not forge_app.released_manual_zip(d, tag.lstrip("v")).is_file():
            print(f"FAIL {tag}: no {forge_app.manual_zip(tag.lstrip('v'))} asset on the GitHub release (rule #60918). "
                  f"Build one with 'full_install_zip.py build' and 'gh release upload'.")
            return 1
        if forge_app.new() and len(zips) < 2:
            print(f"FAIL {tag}: no {forge_app.linux_zip(tag.lstrip('v'))} on the GitHub release: Linux players cannot install by hand")
            return 1
        return max(check(z) for z in zips)


def main(argv):
    if len(argv) >= 2 and argv[0] == "check":
        return check(pathlib.Path(argv[1]))
    if len(argv) >= 2 and argv[0] == "check-tag":
        return check_tag(argv[1])
    if argv[:1] == ["build"] and "--prev" in argv and "--out" in argv:
        arg = lambda k: pathlib.Path(argv[argv.index(k) + 1])
        return build(arg("--prev"), arg("--out"))
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
