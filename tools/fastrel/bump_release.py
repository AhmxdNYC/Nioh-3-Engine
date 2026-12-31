r"""bump_release.py - bump pack release metadata with ZERO C++ header edits (so single-mod updates rebuild only mod X).

    py -I tools\fastrel\bump_release.py --version 2.0.29 --notes release\notes-v2.0.29.md [--dry-run]

What it updates (all plain shipped text/data files; zero C++ files touched):
  1. release/VERSION
  2. Version= line only in mod/Nioh3EngineFix/manifest.ini, mod/tools/menu/manifest.ini, mod/tools/reports/manifest.ini
  3. release/patch_notes.json + runtime mod/tools/menu/patchnotes.dat (via tools/gen_patch_notes.py)

What it intentionally NEVER touches:
  - mod/Nioh3EngineFix/src/dllmain.cpp (EngineFix reads manifest.ini Version= at runtime)
  - mod/overlay/patchnotes_gen.h (Menu reads patchnotes.dat at runtime)
  - mod/common/ini_defaults_gen.h & mod/bossrush/one/common/ini_defaults_gen.h (content-based rev; only changes if their .ini defaults changed)
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
VERSION_FILE = ROOT / "release" / "VERSION"
RUNTIME_MANIFESTS = (
    "mod/Nioh3EngineFix/manifest.ini",
    "mod/tools/menu/manifest.ini",
    "mod/tools/reports/manifest.ini",
)
VER_RX = re.compile(r"^\d+\.\d+\.\d+$")
MAN_VER_RX = re.compile(r"(?m)^([ \t]*Version[ \t]*=[ \t]*)\S+([ \t]*)$")


def bump_manifest_text(text: str, version: str) -> str:
    if not MAN_VER_RX.search(text):
        raise ValueError("manifest.ini has no Version= line")
    return MAN_VER_RX.sub(rf"\g<1>{version}\g<2>", text, count=1)


def bump(version: str, notes: Path | None = None, root: Path = ROOT, dry_run: bool = False) -> list[str]:
    if not VER_RX.fullmatch(version):
        raise SystemExit(f"REFUSED: version {version!r} must be X.Y.Z")
    if notes is not None and not notes.is_file():
        raise SystemExit(f"REFUSED: notes file not found: {notes}")
    touched = []
    vf = root / "release" / "VERSION"
    if not dry_run:
        vf.write_text(version + "\n", encoding="utf-8", newline="\n")
    touched.append("release/VERSION")
    for rel in RUNTIME_MANIFESTS:
        p = root / rel
        old = p.read_text(encoding="utf-8")
        new = bump_manifest_text(old, version)
        if new != old:
            if not dry_run:
                p.write_text(new, encoding="utf-8", newline="\n" if "\r\n" not in old else "\r\n")
            touched.append(rel)
    if notes is not None and not dry_run:
        r = subprocess.run(
            [sys.executable, "-I", str(root / "tools" / "gen_patch_notes.py"), "--notes", str(notes), "--tag", f"v{version}"],
            cwd=str(root),
            capture_output=True,
            text=True,
        )
        if r.returncode:
            raise SystemExit(f"gen_patch_notes.py failed:\n{r.stdout}{r.stderr}")
        touched += ["release/patch_notes.json", "mod/tools/menu/patchnotes.dat"]
    return touched


def main(argv=None) -> int:
    a = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    a.add_argument("--version", required=True, help="new release version X.Y.Z")
    a.add_argument("--notes", type=Path, help="release notes markdown file (e.g. release/notes-vX.Y.Z.md)")
    a.add_argument("--dry-run", action="store_true", help="show what would be updated without writing")
    o = a.parse_args(argv)
    prev = VERSION_FILE.read_text(encoding="utf-8").strip() if VERSION_FILE.is_file() else "PREV"
    touched = bump(o.version, o.notes, ROOT, o.dry_run)
    verb = "would update" if o.dry_run else "updated"
    print(f"{verb} ({len(touched)} runtime/release files, 0 C++ files): {', '.join(touched)}")
    print("Next step (single-mod build + test + incremental package + smoke):")
    print(f'  py -I tools\\fastrel\\release.py --version {o.version} --prev-version {prev} --sitelive <SITE_DIR> '
          f'--news "{o.version}: <short summary>" --reuse-forge')
    return 0


if __name__ == "__main__":
    sys.exit(main())
