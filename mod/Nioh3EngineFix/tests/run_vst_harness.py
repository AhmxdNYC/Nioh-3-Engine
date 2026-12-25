"""run_vst_harness.py - VST (shadow tile test, four triangles at once) on the game's own code, offline. Not a game test.

    py -I tests/run_vst_harness.py [dump ...]

Maps each local dump at its own address, runs the whole VsmClipmapUpdateLevels stock and with the real cave of src/caves.asm on random
page managers and views (vst_harness.cpp) and compares every byte. The same for MPT (the page countdown, mpt_harness.cpp). No dumps = SKIP.
"""
import pathlib
import re
import struct
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _gamedump import dumps

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "vsttest"
OUT.mkdir(parents=True, exist_ok=True)

asm = (ROOT / "src" / "caves.asm").read_text(encoding="utf-8")
mpt = re.search(r"^caveMpt PROC.*?^caveMpt ENDP", asm, re.S | re.M).group(0)
(OUT / "mpt_cave.asm").write_text("PUBLIC caveMpt, mpt_enable, mpt_count, mpt_resume, mpt_exit\n.data\nmpt_enable DD 0\nmpt_count DQ 0\nmpt_resume DQ 0\n"
                                  "mpt_exit DQ 0\n.code\n" + mpt + "\nEND\n", encoding="utf-8")
proc = re.search(r"^caveVst PROC.*?^caveVst ENDP", asm, re.S | re.M).group(0)
(OUT / "vst_cave.asm").write_text("PUBLIC caveVst, vst_enable, vst_resume, vst_next\nEXTERN VstLevel:PROC\n.data\nvst_enable DD 0\nvst_resume DQ 0\n"
                                  "vst_next DQ 0\n.code\n" + proc + "\nEND\n", encoding="utf-8")
setup = ROOT.parent.parent / "tools" / "msvc" / "setup_x64.bat"
pre = f'call "{setup}" >nul && ' if setup.exists() else ""
for name in ("vst", "mpt"):
    cmd = (pre + f'ml64 /nologo /c /Fo"{OUT}\\{name}_cave.obj" "{OUT}\\{name}_cave.asm" && cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /D_CRT_SECURE_NO_WARNINGS '
           f'"{ROOT}\\tests\\{name}_harness.cpp" "{OUT}\\{name}_cave.obj" /Fo"{OUT}\\\\" /Fe"{OUT}\\{name}_harness.exe"')
    r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
    if r.returncode:
        sys.exit("compile failed\n" + r.stdout + r.stderr)

bad = 0
for img in dumps(sys.argv[1:]):
    site = img.site("VST")
    call = site + (0x1479B4 - 0x14772A)
    plane = call + 5 + img.i32(call + 1)
    base = struct.unpack_from("<Q", img[img.pe + 48:img.pe + 56])[0]
    print(f"== {img.version}: function {site - 0x27E:X}", flush=True)
    args = [f"{v:X}" for v in (base, site - 0x27E, site, site + (0x147A66 - 0x14772A), plane)]
    bad += subprocess.run([str(OUT / "vst_harness.exe"), str(img.path), *args], timeout=900).returncode not in (0, 3)
    args = [f"{v:X}" for v in (base, img.site("MPT") - 7)]
    bad += subprocess.run([str(OUT / "mpt_harness.exe"), str(img.path), *args], timeout=900).returncode not in (0, 3)
sys.exit(1 if bad else 0)
