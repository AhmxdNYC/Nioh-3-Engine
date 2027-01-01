#!/usr/bin/env python3
"""Does a change reach Mod Forge? linux-forge-native.yml asks it first, so an update of single mods does not wait for a build of Mod Forge.

  python launcher/forge-app/tests/check_needed.py BASE      "yes" or "no" for BASE..HEAD, with the reason; into GITHUB_OUTPUT as run=

Not a `paths:` list in the workflow: GitHub compares that only with the first 300 files of a change, and a release can have thousands.
What the mods give to Mod Forge is made at its build from their manifests (release/gen_modules.py). So that list is made for both sides and
compared: a new mod, name, folder or order is a change of Mod Forge, another default of a slider is not. The tests here also open the manifests
and settings files of some mods; a change in those runs them on the release PC (tools/fastrel/suites.json, forge:core_tests).
Anything that cannot be found out counts as yes.
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[3]
READS = (
    "launcher/",                                 # the program and its tests
    ".github/workflows/linux-forge-native.yml",
    "mod/settings/catalog.json",                 # built in (ForgeCore.csproj)
    "release/gen_modules.py",                    # makes the list of the mods
    "release/forge_app.py",                      # builds the program
    "release/forge-linux/",                      # what lies beside it on Linux
    # opened by its tests
    "release/install_mod.py", "release/asi_loader.py", "release/tests/engine_layout_vectors.tsv",
    "mod/shared/key_names.h", "mod/shared/n3manifest.h", "mod/tools/menu/menu/hotkeys.h", "mod/tools/menu/tests/hotkey_cases.txt",
)


def reads(path: str) -> bool:
    return path.startswith(tuple(r for r in READS if r.endswith("/"))) or path in READS


def git(*args, cwd=ROOT) -> str:
    return subprocess.run(["git", "-c", "core.quotepath=off", *args], cwd=cwd, check=True, capture_output=True, text=True, encoding="utf-8").stdout


def mod_list(tree: Path) -> bytes:
    """the list of the mods as Mod Forge takes it in"""
    with tempfile.TemporaryDirectory() as td:
        out = Path(td) / "mods.cs"
        subprocess.run([sys.executable, "-I", "-B", str(tree / "release/gen_modules.py"), "--forge-cs", str(out)], check=True, capture_output=True)
        return out.read_bytes()


def reason(base: str, root: Path = ROOT, listed=mod_list) -> str:
    """why Mod Forge has to be tested; "" when nothing of it changed"""
    changed = git("diff", "--name-only", "--no-renames", "-z", base, "HEAD", cwd=root).split("\0")[:-1]
    hit = [f for f in changed if reads(f)]
    if hit:
        return f"{len(hit)} changed files are read by Mod Forge or its tests: " + ", ".join(hit[:5])
    if not any(f.startswith("mod/") and f.endswith(".ini") for f in changed):
        return ""
    with tempfile.TemporaryDirectory() as td:
        old = Path(td) / "base"
        git("worktree", "add", "--detach", "--quiet", str(old), base, cwd=root)
        try:
            same = listed(old) == listed(root)
        finally:
            git("worktree", "remove", "--force", str(old), cwd=root)
    return "" if same else "the list of the mods that is built into Mod Forge changed"


def main() -> int:
    try:
        why = reason(sys.argv[1])
    except (subprocess.CalledProcessError, OSError, IndexError) as e:
        why = f"cannot compare ({e})"
    print(f"yes: {why}" if why else "no: nothing that Mod Forge is built from or tested with changed")
    if os.environ.get("GITHUB_OUTPUT"):
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as f:
            f.write(f"run={'yes' if why else 'no'}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
