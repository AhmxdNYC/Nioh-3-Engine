"""split_disasm_162556.py DIR - #162556 check: the split functions compile to the base's code, instruction for instruction.
DIR = build/split162556 after tests/split_proof_162556.py (obj_base/obj_new compiled with build.bat's /O2 flags). Runs
'dumpbin /disasm' on obj_base|obj_new psoswap.obj, readfix.obj, replayprof.obj (MSVC env from N3_MSVC_SETUP or the
pmsvc setup) and prints, per function, instruction and call counts base vs split, every call to a split helper, and whether
the instruction stream is identical once anon-namespace ids (A0x...), code addresses and $LN labels are masked.
Ends "SAME CODE, NO HELPER CALLS"."""
import os
import re
import subprocess
import sys
from collections import Counter

if "void ThreadHook(" not in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "replayprof.cpp"), encoding="utf-8").read():
    print("#162556 replayprof Thread cut undone (recut #163297/#163334): judged by split_proof_162556.py recut check (all 3 TUs)")
    sys.exit(0)
D = sys.argv[1]
SETUP = os.environ.get("N3_MSVC_SETUP") or r"C:\Users\User\pmsvc\msvc\setup_x64.bat"
CHECKS = [("psoswap", "Start", r"Start(Off|HotCheck|Log)"), ("readfix", "Init", r"Init(Cache|Aq)"),
          ("replayprof", "Thread", r"Thread(WaitRenderer|Hook|ReadyLog)")]


def disasm(obj):
    r = subprocess.run(f'cmd /s /c "call "{SETUP}" >nul && dumpbin /nologo /disasm "{obj}""', capture_output=True, text=True,
                       errors="replace")
    return r.stdout


def fn(text, name):
    """instructions of the function (C++ '?name@...' or extern "C" 'name:'), address and code bytes dropped"""
    out, on = [], False
    for line in text.splitlines():
        if re.match(r"^\S.*:\s*$", line) or re.match(r"^\?\S+ \(", line):
            on = line.startswith("?" + name + "@") or line.strip() == name + ":"
            continue
        if on and re.match(r"^\s+[0-9A-F]{16}:", line):
            out.append(re.sub(r"A0x[0-9a-f]{8}", "A0x#", re.sub(r"^\s+[0-9A-F]{16}:\s+(?:[0-9A-F]{2} )+\s*", "", line)).strip())
    return out


def masked(ins):
    return [re.sub(r"\b[0-9A-F]{6,}h?\b", "X", re.sub(r"\$LN\d+", "$LN", i)) for i in ins]


ok = True
for tu, name, hre in CHECKS:
    res = []
    for side in ("obj_base", "obj_new"):
        ins = fn(disasm(os.path.join(D, side, tu + ".obj")), name)
        assert ins, (side, tu, name)
        res.append((ins, Counter(re.sub(r"^call\s+", "", i) for i in ins if i.startswith("call"))))
    (ib, cb), (inn, cn) = res
    helper = [c for c in cn if re.search(r"(^|\?|\$)" + hre + r"(@|\b)", c)]
    same = masked(ib) == masked(inn)
    print(f"{name}: instrs base {len(ib)} split {len(inn)}; calls base {sum(cb.values())} split {sum(cn.values())}; "
          f"helper calls in split: {len(helper)} {helper}; call multiset equal: {cb == cn}; instruction stream identical: {same}")
    if cb != cn:
        print("   only base :", dict(cb - cn))
        print("   only split:", dict(cn - cb))
    ok &= not helper and same
print("SAME CODE, NO HELPER CALLS" if ok else "CODE DIFFERS OR HELPER CALLS PRESENT")
sys.exit(0 if ok else 1)
