"""split_disasm_162099.py DIR - #162099 check: the split functions keep no out-of-line helper call.
DIR = build/split162099 after tests/split_proof_162099.py (obj_base/obj_new compiled with build.bat's /O2 flags). Runs
'dumpbin /disasm' on obj_base|obj_new gimerge.obj, gpuprof.obj, psoswap.obj (MSVC env from N3_MSVC_SETUP or the pmsvc
setup) and prints, per function, instruction and call counts base vs split and every call to a split helper.
Ends "NO HELPER CALLS"."""
import os
import re
import subprocess
import sys
from collections import Counter

if "void GmHookDevVt(" not in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "gimerge.cpp"), encoding="utf-8").read():
    print("#162099 split undone (recut #163154): no helpers left, see split_proof_162099.py recut check")
    sys.exit(0)
D = sys.argv[1]
SETUP = os.environ.get("N3_MSVC_SETUP") or r"C:\Users\User\pmsvc\msvc\setup_x64.bat"
CHECKS = [("gimerge", "HookDevice", r"Gm(HookDevVt|ProbeResVt)"), ("gpuprof", "InternName", r"GpName(Ascii|Digits|Insert)"),
          ("psoswap", "IndexHot", r"Psh(Name|ScanDir|Commit)")]


def disasm(obj):
    r = subprocess.run(f'cmd /s /c "call "{SETUP}" >nul && dumpbin /nologo /disasm "{obj}""', capture_output=True, text=True,
                       errors="replace")
    return r.stdout


def fn(text, name):
    out, on = [], False
    for line in text.splitlines():
        if re.match(r"^\S.*:\s*$", line) or re.match(r"^\?\S+ \(", line):
            on = line.startswith("?" + name + "@")
            continue
        if on and re.match(r"^\s+[0-9A-F]{16}:", line):
            out.append(line)
    return out


ok = True
for tu, name, hre in CHECKS:
    res = []
    for side in ("obj_base", "obj_new"):
        ins = fn(disasm(os.path.join(D, side, tu + ".obj")), name)
        assert ins, (side, tu, name)
        res.append((len(ins), Counter(re.sub(r"A0x[0-9a-f]{8}", "A0x#", re.sub(r".*call\s+", "", i).strip())
                                      for i in ins if re.search(r"\scall\s", i))))
    (nb, cb), (nn, cn) = res
    helper = [c for c in cn if re.match(r"\?" + hre + "@", c)]
    print(f"{name}: instrs base {nb} split {nn}; calls base {sum(cb.values())} split {sum(cn.values())}; "
          f"helper calls in split: {len(helper)} {helper}; call multiset equal: {cb == cn}")
    if cb != cn:
        print("   only base :", dict(cb - cn))
        print("   only split:", dict(cn - cb))
    ok &= not helper  # a call-multiset shift (inliner budget) is reported, not failed: the three are one-time init paths
print("NO HELPER CALLS" if ok else "HELPER CALLS PRESENT")
sys.exit(0 if ok else 1)
