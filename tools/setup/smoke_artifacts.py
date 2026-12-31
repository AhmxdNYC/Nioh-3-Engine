"""Clean-room launch gate for the installer artifacts (#187316).

v1.8.97's Nioh3-Setup.exe (also v1.8.94, v1.8.88) was packaged without the `updater` module and crashed
on a player's PC at launch: "ModuleNotFoundError: No module named 'updater'". Nothing ran the built file.
This copies each artifact into its own fresh temp folder and runs it there with no repo on the path and
no PYTHON* variables, so only what is inside the bundle can be imported. Nothing is installed.

  py -I tools/setup/smoke_artifacts.py [--old-ok] FILE...   (Nioh3-Setup.exe, Nioh3Updater.exe, *.pyz)

Nioh3-Setup.exe / .pyz  : `--help` and `--self-check` (imports + payload.zip + version.txt)
Nioh3Updater.exe        : `--help` (all of updater.py's imports run before argparse); the helpers of the Saves mod (*SaveSlots*.pyz) too
--old-ok: a Setup built before --self-check existed passes on `--help` alone (for checking old releases).
Exit 0 = every file PASS.
"""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

CRASH_MARKS = ("Traceback (most recent call last)", "ModuleNotFoundError", "ImportError",
               "Failed to execute script", "[PYI-")


def clean_env():
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("PYTHON")}
    env["PYTHONNOUSERSITE"] = "1"
    return env


def launch(path, args, cwd):
    if path.suffix.lower() == ".pyz":
        cmd = [sys.executable, "-I", str(path), *args]
    else:
        cmd = [str(path), *args]
    r = subprocess.run(cmd, cwd=cwd, env=clean_env(), capture_output=True, text=True, errors="replace",
                       timeout=180, stdin=subprocess.DEVNULL)
    return r.returncode, (r.stdout or "") + (r.stderr or "")


def check(src, old_ok=False):
    src = Path(src).resolve()
    kind = "other" if "updater" in src.name.lower() or "saveslots" in src.name.lower() else "setup"
    with tempfile.TemporaryDirectory(prefix="nioh3-smoke-") as tmp:
        exe = Path(tmp) / src.name
        shutil.copy2(src, exe)
        steps = [["--help"]] + ([["--self-check"]] if kind == "setup" else [])
        for args in steps:
            rc, out = launch(exe, args, tmp)
            crash = next((m for m in CRASH_MARKS if m in out), None)
            if args == ["--self-check"] and old_ok and rc != 0 and "unrecognized arguments: --self-check" in out:
                return True, f"PASS {src.name}: --help OK (old build, no --self-check)"
            if rc != 0 or crash or (args == ["--help"] and "usage:" not in out) or \
                    (args == ["--self-check"] and "SELF-CHECK OK" not in out):
                tail = " | ".join(out.strip().splitlines()[-4:])
                return False, f"FAIL {src.name} {' '.join(args)}: exit {rc}{', ' + crash if crash else ''}: {tail}"
        last = next((l for l in out.splitlines() if l.startswith("SELF-CHECK OK")), "--help OK")
        return True, f"PASS {src.name}: {last}"


def main(argv=None):
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--old-ok", action="store_true")
    a.add_argument("files", nargs="+")
    o = a.parse_args(argv)
    ok = True
    for f in o.files:
        good, line = check(f, o.old_ok)
        print(line)
        ok &= good
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
