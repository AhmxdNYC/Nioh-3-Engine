"""split_disasm_162841.py DIR - #162841 check: the split functions compile to the base's code, instruction for instruction.
DIR = build/split162841 after tests/split_proof_162841.py (obj_base/obj_new compiled with build.bat's /O2 flags). Runs
'dumpbin /disasm' on obj_base|obj_new gpuprof.obj, cbvupload.obj, psojournal.obj (MSVC env from N3_MSVC_SETUP or the
pmsvc setup) and prints, per function, instruction and call counts base vs split, every call to a split helper, and whether
the instruction stream is identical once anon-namespace ids (A0x...), code addresses and $LN labels are masked.
Then every other function of the three objs: identical masked instruction stream (the helpers' own uncalled
COMDAT copies skipped). Ends "SAME CODE, NO HELPER CALLS"."""
import os
import re
import subprocess
import sys
from collections import Counter

D = sys.argv[1]
SETUP = os.environ.get("N3_MSVC_SETUP") or r"C:\Users\User\pmsvc\msvc\setup_x64.bat"
CHECKS = [("gpuprof", "Start@gp", r"Start(Gp2Log|Needs|Mpc|MlpLog|Gq)"),
          ("cbvupload", "Start@cbvupload", r"Start(CbfGate|Rec|Switches|Tbl|Log)"),
          ("psojournal", "EngineCreate", r"Engine(BootLoad|BootStore|Store)")]  # EngineCreate<Call>: its 3 instantiations
HELPER_RE = r"Start(Gp2Log|Needs|Mpc|MlpLog|Gq)@|Start(CbfGate|Rec|Switches|Tbl|Log)@|Engine(BootLoad|BootStore|Store)@"


def disasm(obj):
    r = subprocess.run(f'cmd /s /c "call "{SETUP}" >nul && dumpbin /nologo /disasm "{obj}""', capture_output=True, text=True,
                       errors="replace")
    return r.stdout


def fn(text, name):
    """instructions of the function (C++ '?name@...' or extern "C" 'name:'), address and code bytes dropped"""
    out, on = [], False
    for line in text.splitlines():
        if re.match(r"^\S.*:\s*$", line) or re.match(r"^\?\S+ \(", line):
            on = re.match(r"^\?(\?\$)?" + name + "@", line) is not None or line.strip() == name + ":"  # ??$ = template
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
def allfns(text):
    """every function of a dumpbin /disasm listing -> masked instruction list ($LN labels fold into the enclosing fn)"""
    d, cur = {}, None
    for line in text.splitlines():
        m = re.match(r"^(\?\S+|\w+) \(|^(\S+):\s*$", line)
        if m and not line.startswith(" ") and not re.match(r"^\$LN\d+:", line):
            cur = re.sub(r"A0x[0-9a-f]{8}", "A0x#", m.group(1) or m.group(2))
            d[cur] = []
            continue
        if cur and re.match(r"^\s+[0-9A-F]{16}:", line):
            ins = re.sub(r"A0x[0-9a-f]{8}", "A0x#", re.sub(r"^\s+[0-9A-F]{16}:\s+(?:[0-9A-F]{2} )+\s*", "", line).strip())
            d[cur].append(ins)
    return {k: masked(v) for k, v in d.items()}


for tu, _, _ in CHECKS:
    b = allfns(disasm(os.path.join(D, "obj_base", tu + ".obj")))
    n = allfns(disasm(os.path.join(D, "obj_new", tu + ".obj")))
    diff = [k for k in b if b[k] != n.get(k)]
    extra = [k for k in n if k not in b and not re.search(HELPER_RE, k)]
    print(f"{tu}.obj: every function: base {len(b)}, differ {len(diff)}, new non-helper {len(extra)}")
    for k in (diff + extra)[:5]:
        print("   ", k[:120])
    ok &= not diff and not extra
print("SAME CODE, NO HELPER CALLS" if ok else "CODE DIFFERS OR HELPER CALLS PRESENT")
sys.exit(0 if ok else 1)
