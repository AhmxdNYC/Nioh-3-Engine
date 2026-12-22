"""Builds and runs the offline tests of the report rules and of the tool service ABIs (mod/shared/abi/tests, as C and as C++).

No game, no network. Needs the MSVC wrapper tools/msvc/setup_x64.bat or a developer prompt.
"""
import json
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
ABI = REPO / "mod" / "shared" / "abi" / "tests"
SETUP = REPO / "tools" / "msvc" / "setup_x64.bat"
FLAGS = "/nologo /W4 /O2 /MT /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS"


def run(args, cwd, want=0):
    r = subprocess.run(args, cwd=cwd, capture_output=True, text=True, timeout=60)
    print((r.stdout + r.stderr).strip())
    if want is not None and r.returncode != want:
        sys.exit(f"FAILED: {Path(args[0]).name} returned {r.returncode}")


with tempfile.TemporaryDirectory(prefix="n3-reports-core-") as folder:
    out = Path(folder)
    def lit(s):  # a C string of the UTF-8 bytes
        return " ".join('"%s"' % (chr(b) if 32 <= b < 127 and b not in b'"\\?' else "\\%03o" % b) for b in s.encode("utf-8")) or '""'

    rows = []
    for c in json.loads((HERE / "scrub_cases.json").read_text(encoding="utf-8")):
        users = "{" + ", ".join([lit(u) for u in c["users"]] + ["nullptr"]) + "}"
        rows.append("    {" + ", ".join([lit(c["name"]), lit(c["game"]), lit(c["profile"]), users, lit(c["pc"]), lit(c["in"]), lit(c["out"])]) + "},")
    (out / "scrub_cases.h").write_text("static const ScrubCase kScrubCases[] = {\n" + "\n".join(rows) + "\n};\n")
    jobs = [(HERE / "reports_core_test.cpp", "reports_core_test.exe", f'/EHsc /std:c++17 /I"{out}"'),
            (HERE / "reports_seh_test.cpp", "reports_seh_test.exe", "/EHsc /std:c++17")]
    abi = sorted(ABI.glob("*_test.c"))
    for t in abi:
        jobs += [(t, t.stem + "_c.exe", "/std:c11"), (t.with_suffix(".cpp"), t.stem + "_cpp.exe", "/EHsc /std:c++17")]
    lines = ["@echo off"] + ([f'call "{SETUP}" >nul || exit /b 1'] if SETUP.is_file() else [])
    for i, (src, exe, flags) in enumerate(jobs):
        lines.append(f'cl {FLAGS} {flags} "{src}" /Fo"{out}\\{i}.obj" /Fe"{out}\\{exe}" || exit /b 1')
    (out / "build.cmd").write_text("\n".join(lines) + "\n")
    r = subprocess.run(["cmd.exe", "/d", "/c", str(out / "build.cmd")], cwd=out, capture_output=True, text=True, timeout=300)
    if r.returncode or "warning" in r.stdout:
        print(r.stdout[-4000:], r.stderr[-2000:])
        sys.exit("FAILED: the tests did not build cleanly")
    run([str(out / "reports_core_test.exe")], out)
    run([str(out / "reports_seh_test.exe"), "crash", str(out / "filters.txt")], out, None)
    said = (out / "filters.txt").read_text()
    if said != "report game before ":
        sys.exit(f"FAILED: the filters ran as '{said}'")
    print("filter chain on a real crash: ok")
    for t in abi:
        run([str(out / (t.stem + "_c.exe"))], out)
        run([str(out / (t.stem + "_cpp.exe"))], out)
print("ALL PASSED: reports core")
