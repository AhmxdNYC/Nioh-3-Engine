"""Build Nioh3-Setup-Linux.pyz: one runnable file (python3 Nioh3-Setup-Linux.pyz) with the manual-setup zip inside.

  py -I tools/setup/build_linux.py Nioh3-<ver>-manual-setup.zip OUT.pyz      (with the new Mod Forge: Nioh3-<ver>-linux.zip)
"""
import pathlib
import re
import subprocess
import sys
import zipfile

ROOT = pathlib.Path(__file__).resolve().parents[2]


def main(src, out):
    src, out = pathlib.Path(src), pathlib.Path(out)
    if subprocess.run([sys.executable, "-I", str(ROOT / "release/full_install_zip.py"), "check", str(src)]).returncode:
        raise SystemExit("Payload is not a complete manual-setup zip")
    sys.path.insert(0, str(ROOT / "release"))
    import forge_app
    with zipfile.ZipFile(src) as z:
        if forge_app.new() and forge_app.TARBALL not in z.namelist():
            raise SystemExit(f"REFUSED: {src.name} has no Mod Forge for Linux; the Setup for Linux needs the zip that ends in -linux.zip")
    version = re.search(r"\d+\.\d+\.\d+", src.name).group(0)
    with open(out, "wb") as f:
        f.write(b"#!/usr/bin/env python3\n")
        with zipfile.ZipFile(f, "w", zipfile.ZIP_DEFLATED) as z:
            z.write(ROOT / "tools/setup/setup.py", "setup.py")
            z.writestr("__main__.py", "import sys, setup\nsys.exit(setup.main())\n")
            for name in ("install_mod.py", "engine_layout.py", "clean_install.py"):
                z.write(ROOT / "release" / name, name)
            z.write(ROOT / "tools/updater/updater.py", "updater.py")
            z.write(src, "payload.zip", compress_type=zipfile.ZIP_STORED)
            z.writestr("version.txt", version)
    # Gate (#187316): run the .pyz from an empty temp folder with no repo on the path.
    if subprocess.run([sys.executable, "-I", str(ROOT / "tools/setup/smoke_artifacts.py"), str(out)]).returncode:
        raise SystemExit(f"Built {out.name} fails its clean-folder launch check; do not ship it")
    print(f"Ready: {out} ({version})")


if __name__ == "__main__":
    main(*sys.argv[1:3])
