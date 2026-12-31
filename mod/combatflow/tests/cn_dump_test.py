r"""cn_dump_test.py - runs cn_dump_test.exe (see cn_dump_test.c) on every game dump that is there, in every way.

    py -I mod/combatflow/tests/cn_dump_test.py EXE
"""
import pathlib
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[3] / "tools"))
import anybuild_patterns as ab  # noqa: E402

bad = 0
for ver, path in list(ab.DUMPS.items()) + [("2.02", ab.V202)]:
    if not path.exists():
        print("  %s: dump not found - SKIP" % ver)
        continue
    for way in ("on", "first", "module", "miss", "claimed"):
        r = subprocess.run([str(pathlib.Path(sys.argv[1]).resolve()), str(path), way], capture_output=True, text=True, timeout=180)
        bad += r.returncode != 0
        print("  %s %s" % (ver, r.stdout.strip().splitlines()[-1] if r.stdout.strip() else "no output"), "(exit %d)" % r.returncode)
        if r.returncode:
            print(r.stdout, r.stderr)
print("cn_dump_test: %s" % ("FAILED" if bad else "ok"))
sys.exit(1 if bad else 0)
