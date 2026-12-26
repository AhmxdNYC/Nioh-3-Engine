"""run_m1_harness.py - M1 (page-pool capacity sum once per call) on the game's own code, offline. Not a game test.

    py -I tests/run_m1_harness.py [dump ...]

Cuts MeshletRequestWorker out of each local dump (3.00.02, 3.00.01, 2.02; places found by the patches.json patterns), runs it stock
and with the real caves of src/caves.asm on random inputs (m1_harness.cpp) and compares every write and every call. The code bytes stay
in build/ and are deleted afterwards. No dumps = SKIP.
"""
import pathlib
import re
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _gamedump import dumps

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "m1test"
OUT.mkdir(parents=True, exist_ok=True)

asm = (ROOT / "src" / "caves.asm").read_text(encoding="utf-8")
procs = re.search(r"^M1_FIRST EQU.*?^caveM1cReset ENDP", asm, re.S | re.M).group(0)
(OUT / "m1_caves.asm").write_text(
    "PUBLIC m1_enable, m1_refresh, m1_resume, m1_stock, m1c_resume, caveM1, caveM1cReset\n.data\nm1_enable DD 0\nm1_refresh DD 0\n"
    "m1_resume DQ 0\nm1_stock DQ 0\nm1c_resume DQ 0\n.code\n" + procs + "\nEND\n", encoding="utf-8")
setup = ROOT.parent.parent / "tools" / "msvc" / "setup_x64.bat"
pre = f'call "{setup}" >nul && ' if setup.exists() else ""
cmd = (pre + f'ml64 /nologo /c /Fo"{OUT}\\m1_caves.obj" "{OUT}\\m1_caves.asm" && cl /nologo /O2 /MT /EHsc /std:c++17 /W4 '
       f'"{ROOT}\\tests\\m1_harness.cpp" "{OUT}\\m1_caves.obj" /Fo"{OUT}\\\\" /Fe"{OUT}\\m1_harness.exe"')
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    sys.exit("compile failed\n" + r.stdout + r.stderr)

bad = 0
for img in dumps(sys.argv[1:]):
    total, reset = img.site("M1"), img.site("M1C")
    fn = total - 0x2A1                             # A0E51 - A0BB0
    assert img[fn:fn + 3] == b"\x4C\x8B\xDC" and reset - fn == 0x141, "MeshletRequestWorker has another shape"
    call = lambda at: at + 5 + img.i32(at + 1)     # noqa: E731
    mark, mapped, done = fn + 0x4BC, fn + 0x448, fn + 0x561
    assert img[mark:mark + 1] == img[mapped:mapped + 1] == b"\xE8", "call sites moved"
    part = call(mark)
    size = part + 0x100 - fn
    assert 0x5B0 < size < 0x4000, "the helper is too far away"
    blob = OUT / "worker.bin"
    blob.write_bytes(img[fn:fn + size])
    print(f"== {img.version}: worker {fn:X}", flush=True)
    args = [f"{v:X}" for v in (fn, size, part - fn, mark - fn, mapped - fn, done - fn if img[done:done + 1] == b"\xE9" else 0, total - fn, reset - fn)]
    bad += subprocess.run([str(OUT / "m1_harness.exe"), str(blob), *args], timeout=300).returncode != 0
    blob.unlink()
sys.exit(1 if bad else 0)
