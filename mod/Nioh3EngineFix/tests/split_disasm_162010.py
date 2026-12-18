"""split_disasm_162010.py DIR - #162010 check: CbuTableCall keeps no out-of-line Cbu* helper call after the split.
DIR = build/split162010 after tests/split_proof_162010.py (it compiles obj_base/obj_new cbvupload.obj with build.bat's /O2
flags), with 'dumpbin /disasm' of obj_base|obj_new cbvupload.obj written to base.asm / new.asm. Prints instruction and call
counts base vs split and every call to a split helper. Ends "NO HELPER CALLS"."""
import re
import sys
from collections import Counter

D = sys.argv[1]


def fn(path, name):
    out, on = [], False
    for line in open(path, encoding="utf-8", errors="replace"):
        if re.match(r"^\S.*:\s*$", line) or re.match(r"^\?\S+ \(", line):
            on = line.startswith(name + ":")
            continue
        if on and re.match(r"^\s+[0-9A-F]{16}:", line):
            out.append(line.rstrip())
    return out


res = []
for f in ("base.asm", "new.asm"):
    ins = fn(D + "/" + f, "CbuTableCall")
    assert ins, f
    res.append((len(ins), Counter(re.sub(r"A0x[0-9a-f]{8}", "A0x#", re.sub(r".*call\s+", "", i))
                                  for i in ins if re.search(r"\scall\s", i))))
(nb, cb), (nn, cn) = res
helper = [c for c in cn if re.match(r"\?Cbu[A-Z]", c)]
print(f"CbuTableCall: instrs base {nb} split {nn}; calls base {sum(cb.values())} split {sum(cn.values())}; "
      f"helper calls in split: {len(helper)} {helper}; call multiset equal: {cb == cn}")
if cb != cn:
    print("   only base :", dict(cb - cn))
    print("   only split:", dict(cn - cb))
print("NO HELPER CALLS" if not helper and cb == cn else "HELPER CALLS PRESENT")
sys.exit(0 if not helper and cb == cn else 1)
