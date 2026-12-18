"""split_disasm_162148.py DIR - #162148 check: the split functions keep no out-of-line helper call.
DIR = build/split162148 after tests/split_proof_162148.py (obj_base/obj_new compiled with build.bat's /O2 flags). Runs
'dumpbin /disasm' on obj_base|obj_new pmode.obj, cbvstage.obj, replayprof.obj (MSVC env from N3_MSVC_SETUP or the pmsvc
setup) and prints, per function, instruction and call counts base vs split and every call to a split helper.
Ends "NO HELPER CALLS"."""
import os
import re
import subprocess
import sys
from collections import Counter

if "bool CbfUsable(" not in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "cbvstage.cpp"), encoding="utf-8").read():
    print("#162148 cbvstage Create cut undone (recut #163297/#163334): judged by split_proof_162148.py recut check (all 3 TUs)")
    sys.exit(0)
D = sys.argv[1]
SETUP = os.environ.get("N3_MSVC_SETUP") or r"C:\Users\User\pmsvc\msvc\setup_x64.bat"
CHECKS = [("pmode", "ChainOf", r"Pm(OverRate|ChainHz|ChainState)"), ("cbvstage", "Create", r"Cbf(Usable|Rings|MapSub)"),
          ("replayprof", "VerifyLayout", r"Rpf(LoopOk|SubOk|WaitOk|Table)")]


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
    ok &= not helper  # a call-multiset shift (inliner budget) is reported, not failed: report it
print("NO HELPER CALLS" if ok else "HELPER CALLS PRESENT")
sys.exit(0 if ok else 1)
