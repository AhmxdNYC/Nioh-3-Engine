r"""run_testkit_harness.py - the built Nioh3TestKit.dll in a stand-in for the game (testkit_harness.cpp). Not a game test.

    py -I tests/run_testkit_harness.py [CASE ...]      after build.bat has linked build\Nioh3TestKit.dll

Every case is its own process with its own copy of the DLL, its ini and its log:
  off              all keys 0: no thread, no hook, no file, Core not asked for anything
  full             tour to its end with the saves blocked; pad, menu commands and scripted keys; a mod that hooks the pad after the tools
                   sees the virtual pad
  mod-hooked-first the other load order: another mod sits on the pad import already. The pad stays off and the log says why
  no-gamestate, no-probe, no-menu, old-menu, v3-menu, old-core, tick-refused, no-tick, claimed, no-controller
                   one partner missing or refusing: only what needs it is off, and the log says so
  dump, dump202    the tour's save block and the pad's game state on the real code of 3.00.02 and of 2.02 (skip without the dumps)
  dump202-moved    the 2.02 code with one field moved: the tour stays out, nothing is patched
Must end ALL PASSED.
"""
import pathlib
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parents[2]
DLL = ROOT / "build" / "Nioh3TestKit.dll"
sys.path.insert(0, str(ROOT.parents[1] / "common/tests"))
import game_dumps  # noqa: E402
DUMPS = {"dump": game_dumps.V30002,
         "dump202": game_dumps.V202}
DUMPS["dump202-moved"] = DUMPS["dump202"]
CASES = ("off", "full", "mod-hooked-first", "no-gamestate", "no-probe", "no-menu", "old-menu", "v3-menu", "old-core", "tick-refused", "no-tick", "claimed",
         "no-controller", "dump", "dump202", "dump202-moved")
ON = {"Tour": 2, "TourStartDelaySec": 1, "VirtualPad": 1}
CASES += ("new-writer",)  # one more call of the function that writes a backup, in a function the tour does not know: the tour stays out


def build():
    setup = REPO / "tools" / "msvc" / "setup_x64.bat"
    out = ROOT / "build" / "t"
    out.mkdir(parents=True, exist_ok=True)
    pre = "" if shutil.which("cl") else f'call "{setup}" >nul && '
    r = subprocess.run(f'cmd /d /s /c "{pre}cl /nologo /O1 /MT /EHsc /std:c++17 /W4 /WX /D_CRT_SECURE_NO_WARNINGS "{ROOT}\\tests\\testkit_harness.cpp" '
                       f'/Fo"{out}\\\\" /Fe"{out}\\testkit_harness.exe" /link kernel32.lib user32.lib"', capture_output=True, text=True)
    if r.returncode:
        sys.exit("compile failed\n" + r.stdout[-4000:] + r.stderr[-1000:])
    return out / "testkit_harness.exe"


def run(exe, case, tmp):
    d = tmp / case
    d.mkdir()
    shutil.copy2(DLL, d)
    text = (ROOT / "Nioh3TestKit.ini").read_text(encoding="utf-8")
    for k, v in (ON.items() if case != "off" else ()):
        assert f"\n{k} = " in text, k
        text = "\n".join(f"{k} = {v}" if ln.startswith(f"{k} = ") else ln for ln in text.splitlines())
    (d / "Nioh3TestKit.ini").write_text(text, encoding="utf-8")
    r = subprocess.run([str(exe), case, str(d / "Nioh3TestKit.dll"), str(DUMPS.get(case, ""))], capture_output=True, text=True, errors="replace", timeout=180)
    ok = r.returncode == 0 and r.stdout.strip().endswith("PASSED") and "FAIL" not in r.stdout
    print(f"  {case}: {'ok' if ok else 'FAILED (exit %s)' % r.returncode}")
    if not ok:
        print(r.stdout[-6000:], r.stderr[-1000:])
    return ok


def main():
    want = sys.argv[1:] or CASES
    if not DLL.is_file():
        sys.exit(f"{DLL} is not built")
    exe, bad = build(), []
    with tempfile.TemporaryDirectory(prefix="testkit_") as t:
        for c in want:
            if c in DUMPS and not game_dumps.there(DUMPS[c]):
                continue
            if not run(exe, c, pathlib.Path(t)):
                bad.append(c)
    print(f"TESTKIT: FAILED {bad}" if bad else "TESTKIT: ALL PASSED")
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main())
