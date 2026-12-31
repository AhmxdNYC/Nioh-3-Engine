r"""run_installs_on_dumps_test.py - C419, CBN / CBT and every guard of PadListGuard install themselves on every game image that is
there, with the shipped settings, and leave no "not installed" or "skipped" line. Then the game's own function with the inlined pad map
lookup (#96) runs out of that image with a missing pad and with a null node (3.00.x; 2.02 has no such copy). Not a game test.

    py -I tests/run_installs_on_dumps_test.py [dump ...]     each run must end ALL PASSED

The version the mod knows runs twice: with its fixed addresses and with every address found by pattern.
"""
import json
import pathlib
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _gamedump import dumps  # noqa: E402
from _harness import ROOT, msvc_prefix  # noqa: E402

MOD = ROOT.parent
od = ROOT / "build" / "installs"
od.mkdir(parents=True, exist_ok=True)
exe = od / "installs_on_dumps_test.exe"
src = [ROOT / "tests" / "installs_on_dumps_test.cpp", ROOT / "src" / "gamerva.cpp", MOD / "perf" / "cbvupload.cpp", MOD / "perf" / "cbvstage.cpp",
       MOD / "perf" / "meshflags.cpp", MOD / "perf" / "dxb_pack.cpp", MOD / "perf" / "dxb_batches.cpp", MOD / "perf" / "dxbinstall.cpp", MOD / "input" / "unfocused.cpp", MOD / "loading" / "loadonly.cpp", MOD / "perf" / "kicklimit.cpp", MOD / "perf" / "gridfast.cpp", MOD / "perf" / "uimirror.cpp", MOD / "fps120" / "charhelp.cpp", MOD / "crash_guards" / "padguard.cpp"]
cmd = msvc_prefix() + 'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE {s} /Fo"{o}\\\\" /Fe"{e}" /link kernel32.lib user32.lib'.format(
    s=" ".join(f'"{s}"' for s in src), o=od, e=exe)
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-6000:], r.stderr[-2000:])
    sys.exit("compile failed")
stamp = int(json.loads((ROOT / "patches.json").read_text(encoding="utf-8"))["build"]["timestamp"], 0)
bad = 0
for img in dumps(sys.argv[1:]):
    for known in ("0", "1") if img.stamp == stamp else ("0",):
        sys.stdout.flush()
        rc = subprocess.run([str(exe), str(img.path), str(ROOT / "Nioh3EngineFix.ini"), known]).returncode
        if rc not in (0, 1):
            print(f"FAILED: {img.version}: crashed ({rc & 0xFFFFFFFF:08X})")
        bad += rc != 0
sys.exit(1 if bad else 0)
