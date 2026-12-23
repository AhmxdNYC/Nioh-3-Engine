"""The one command after adding a mod folder or changing a manifest: brings every generated module list up to date and lets its build.bat check its links.
    py -I tools/gen_mods.py --write
    py -I tools/gen_mods.py            check only: exit 1 when a list is out of date"""
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GENERATORS = ("release/gen_modules.py", "tools/gen_our_modules.py", "mod/settings/generate_catalog.py", "tools/gen_build_calls.py")


def main(argv):
    if set(argv) - {"--write"}:
        print(__doc__)
        return 2
    bad = 0
    for g in GENERATORS:
        args = ([] if g.endswith("generate_catalog.py") else ["--write"]) if argv else (["--check"] if g.endswith("generate_catalog.py") else [])
        bad |= subprocess.run([sys.executable, "-I", str(ROOT / g), *args], cwd=ROOT).returncode != 0
    return int(bad)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
