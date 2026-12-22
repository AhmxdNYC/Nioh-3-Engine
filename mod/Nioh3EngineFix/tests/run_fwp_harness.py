"""run_fwp_harness.py - FWP frame-wait park offline test (../perf/framewaitpark.h, #101247). Not a game test.

    py -I tests/run_fwp_harness.py

1. Builds tests/fwp_harness.cpp (includes ../perf/framewaitpark.h, the code caveFwp calls) into build/fwptest and runs it: a worker
   clears bit 0 of a fake job after 5..3000 us; mode 2 (stock shape) vs mode 1 (park). Never returns while bit 0 is set;
   for waits >= 1 ms (past the 200 us spin) the park halves the caller CPU cycles; >= 300 us it kicks 10x less. Prints the added wake latency.
2. Source wiring: patches.json FWP site/deps, caveFwp in caves.asm, kidswaits.cpp reads [Patches] FWP (default 0); #188110: the ini,
   shipped defaults and menu no longer show FWP (no CPU/fps gain Nov 14, dev-only key).
Must end ALL PASSED.
"""
import sys as _efs_sys, pathlib as _efs_pl; _efs_sys.path.insert(0, str(_efs_pl.Path(__file__).resolve().parents[1] / "tools")); from ef_src import EfSrc  # src/ + feature folders (TASK #186944)
import json
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "fwptest"
OUT.mkdir(parents=True, exist_ok=True)
fails = []


def check(c, msg):
    if not c:
        fails.append(msg)
    return c


setup = REPO / "tools" / "msvc" / "setup_x64.bat"
if not setup.exists():  # git worktree: tools\msvc is not tracked, use the main checkout's portable MSVC
    setup = pathlib.Path(r"tools\msvc\setup_x64.bat")
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{t}\\fwp_harness.cpp" '
    '/Fo"{o}\\\\" /Fe"{o}\\fwp_harness.exe" /link kernel32.lib'
).format(o=OUT, t=ROOT / "tests")
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-3000:], r.stderr[-2000:])
    print("FAILED: harness build")
    sys.exit(1)
r = subprocess.run([str(OUT / "fwp_harness.exe")], capture_output=True, text=True, timeout=300)
print(r.stdout)
check(r.returncode == 0 and "ALL PASSED" in r.stdout, "harness: %s" % (r.stdout.strip().splitlines()[-1:] or ["no output"]))

doc = json.loads((ROOT / "patches.json").read_text(encoding="utf-8"))
site = [s for s in doc["sites"] if s.get("id") == "FWP"]
check(len(site) == 1 and site[0]["target"] == "caveFwp" and site[0]["kind"] == "jmp" and site[0]["len"] == 7, "patches.json FWP site")
check(sum(1 for d in doc["deps"] if d.get("group") == "FWP") == 3, "patches.json FWP deps (3)")
asm = (EfSrc(ROOT) / "caves.asm").read_text(encoding="utf-8")
check("caveFwp PROC FRAME" in asm and "jmp     qword ptr [fwp_resume]" in asm, "caves.asm caveFwp")
dll = (EfSrc(ROOT) / "ef_patch.cpp").read_text(encoding="utf-8")
check('c.fwp = I(L"Patches", L"FWP", 0)' in (EfSrc(ROOT) / "kidswaits.cpp").read_text(encoding="utf-8"), "kidswaits.cpp reads [Patches] FWP default 0")
check({g["group"]: g["resolve"] for g in doc["groups"]}.get("FWP") == "kidswaits::set.fwp != 0", "patches.json group switch (M3 D-F1)")
check("X(caveFwp)" in (EfSrc(ROOT) / "patches_gen.h").read_text(encoding="utf-8") and "GEN_FOR_EACH_TARGET(" in dll, "cave target in the generated table (M3 step 1)")
ini = (ROOT / "Nioh3EngineFix.ini").read_text(encoding="utf-8")
check("\nFWP" not in ini.replace("\r\n", "\n"), "ini does not ship FWP (#188110)")
check('"FWP"' not in (EfSrc(ROOT) / "menu_shipped_defaults.h").read_text(encoding="utf-8"), "no shipped default FWP")
# the row is one of Engine Fix's own (ef_rows_fg.cpp); the field after its key says when it is shown (ef_rows.h struct Row)
rows = "".join(p.read_text(encoding="utf-8") for p in sorted((ROOT / "src").glob("ef_rows*.cpp")))
struct = (ROOT / "src" / "ef_rows.h").read_text(encoding="utf-8")
shown = re.findall(r'"Patches", "FWP",\s*(\w+),', rows)
check(shown == ["Never"] and re.search(r"const char\* key;\s*bool \(\*shown\)\(const Row& r\);", struct) is not None
      and "bool Never(const Row&) { return false; }" in rows and "return !r.key_only && (!r.shown || r.shown(r));" in rows, "menu FWP row hidden")

if fails:
    print("FAILED:")
    for f in fails:
        print("  -", f)
    sys.exit(1)
print("ALL PASSED")
