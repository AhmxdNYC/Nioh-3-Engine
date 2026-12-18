r"""split_proof_162629.py - offline proof for the pc2/1 #162629 CamKiProbe splits (no game):
diag.cpp Walk -> WalkKeepBlob, WalkQueue; diag.cpp MgrShot -> MgrShotReset, MgrShotCopy, MgrShotLens;
diag.cpp ViewObjDiff -> ViewObjClampLim, ViewObjLogPtrs, ViewObjLoad, ViewObjDeltas.

    py -I mod/Nioh3CamKiProbe/tests/split_proof_162629.py [base-rev, default 6e1d0e496 = rewrite/untangle with the claims]

1. every helper is declared static __forceinline;
2. every call is replaced by the helper body with its parameters bound to the call's arguments (split_bind.bind), so a
   swapped argument fails; the rebuilt function's C tokens must equal the base function's;
3. the whole file with the functions rebuilt and the helper definitions removed is token-identical to the base file;
4. one tamper per helper and per dispatcher must be CAUGHT;
5. diag.cpp compiled with build.bat's cl flags (base vs split): warnings equal (line numbers masked);
   the objects stay in build/split162629 for tests/split_disasm_162629.py (dumpbin, whole-object compare);
6. split_bind's argument-binding gate over mod/Nioh3CamKiProbe/src.
Ends "ALL SPLIT PROOFS OK". MSVC: env N3_MSVC_SETUP, else the repo's tools\msvc\setup_x64.bat, else the pmsvc one.
"""
import io
import os
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

CK = Path(__file__).resolve().parents[1]
REPO = CK.parents[1]
sys.path.insert(0, str(REPO / "mod" / "Nioh3Training" / "tests"))
from split_proof_lib import base_text, binding_gate, bind, tokens  # noqa: E402

REV = sys.argv[1] if len(sys.argv) > 1 else "6e1d0e496"
OUT = CK / "build" / "split162629"
FLAGS = "/nologo /c /O2 /MT /EHa /GS /W4 /permissive- /std:c++17 /D_CRT_SECURE_NO_WARNINGS /DNDEBUG"
TUS = ["diag.cpp"]
_setup = Path(os.environ["N3_MSVC_SETUP"]) if os.environ.get("N3_MSVC_SETUP") else REPO / "tools" / "msvc" / "setup_x64.bat"
if not _setup.exists():
    _setup = Path(r"C:\Users\User\pmsvc\msvc\setup_x64.bat")
PRE = ('call "%s" >nul && ' % _setup) if _setup.exists() else ""
SRC = "mod/Nioh3CamKiProbe/src/"

# (label, file, function, [(call statement, helper)])
GROUPS = [
    ("diag.cpp Walk", SRC + "diag.cpp", "Walk",
     [("WalkKeepBlob(q, qi, buf);", "WalkKeepBlob"),
      ("WalkQueue(buf, off, q, depth, qn, seen, sn, qi, player);", "WalkQueue")]),
    ("diag.cpp MgrShot", SRC + "diag.cpp", "MgrShot",
     [("MgrShotReset(phase, player);", "MgrShotReset"),
      ("MgrShotCopy(mgr, phase);", "MgrShotCopy"),
      ("MgrShotLens(phase);", "MgrShotLens")]),
    ("diag.cpp ViewObjDiff", SRC + "diag.cpp", "ViewObjDiff",
     [("ViewObjClampLim(lim);", "ViewObjClampLim"),
      ("ViewObjLogPtrs();", "ViewObjLogPtrs"),
      ("ViewObjLoad(off, a, b, c);", "ViewObjLoad"),
      ("ViewObjDeltas(a, b, c, dAB, dBC);", "ViewObjDeltas")]),
]

TAMPERS = [  # (group, function holding it, old, new) on the split source: one per helper and per dispatcher
    (0, "WalkKeepBlob", "bl->good[0] = 1;", "bl->good[0] = 0;"),
    (0, "WalkQueue", "depth[qn] = depth[qi] + 1;", "depth[qn] = depth[qi] + 2;"),
    (0, "Walk", "WalkKeepBlob(q, qi, buf);", "WalkKeepBlob(seen, qi, buf);"),
    (0, "Walk", "WalkQueue(buf, off, q, depth, qn, seen, sn, qi, player);", "WalkQueue(buf, off, q, depth, sn, seen, qn, qi, player);"),
    (1, "MgrShotReset", "memset(g_mgrSnap[phase], 0, 0x800);", "memset(g_mgrSnap[phase], 0, 0x400);"),
    (1, "MgrShotCopy", "g_mgrLen[phase] + 0x40 <= 0x800;", "g_mgrLen[phase] + 0x40 < 0x800;"),
    (1, "MgrShotLens", "memcpy(&aspect, g_mgrSnap[phase] + 0x17c, 4);", "memcpy(&aspect, g_mgrSnap[phase] + 0x178, 4);"),
    (1, "MgrShot", "MgrShotReset(phase, player);", "MgrShotReset(phase, 0);"),
    (1, "MgrShot", "MgrShotCopy(mgr, phase);", "MgrShotCopy(vt, phase);"),
    (2, "ViewObjClampLim", "if (g_viewObjLen[2] < lim) lim = g_viewObjLen[2];", "if (g_viewObjLen[2] < lim) lim = g_viewObjLen[1];"),
    (2, "ViewObjLogPtrs", "(unsigned long long)g_viewObjPtr[2]);", "(unsigned long long)g_viewObjPtr[1]);"),
    (2, "ViewObjLoad", "memcpy(&c, g_viewObj[2] + off, 4);", "memcpy(&c, g_viewObj[1] + off, 4);"),
    (2, "ViewObjDeltas", "float& dAB, float& dBC) {\n    dAB = fabsf(a - b);", "float& dAB, float& dBC) {\n    dAB = fabsf(a - c);"),
    (2, "ViewObjDiff", "ViewObjLoad(off, a, b, c);", "ViewObjLoad(off, b, a, c);"),
    (2, "ViewObjDiff", "ViewObjDeltas(a, b, c, dAB, dBC);", "ViewObjDeltas(a, b, c, dBC, dAB);"),
]


def func_text(text, name):
    """the top-level definition of name: from the start of its signature line through the matching closing brace"""
    # a forward declaration (diag.cpp: `static void MgrShot(...);`) has a ';' before its next '{': skip it
    m = next((m for m in re.finditer(r"^[A-Za-z_][^\n;{}()]*\b" + name + r"\(", text, re.M)
              if ";" not in text[m.end():text.find("{", m.end())]), None)
    if not m:
        raise KeyError(name)
    i, depth = text.index("{", m.end()), 0
    for j in range(i, len(text)):
        depth += {"{": 1, "}": -1}.get(text[j], 0)
        if depth == 0:
            return text[m.start():j + 1]
    raise ValueError(name)


class GlueError(Exception):
    pass


def put(text, old, new):
    if text.count(old) != 1:
        raise GlueError(old)
    return text.replace(old, new)


def rebuild(s, gi):
    """the split function with every helper call replaced by the helper body, parameters bound to the call's arguments"""
    _, _, name, steps = GROUPS[gi]
    d = func_text(s, name)
    for call, helper in steps:
        d = put(d, call, bind(func_text(s, helper), call))
    return d


def whole(s, gi):
    """the split file with the function rebuilt and the helper definitions removed (comments are not tokens)"""
    _, _, name, steps = GROUPS[gi]
    t = s.replace(func_text(s, name), rebuild(s, gi), 1)
    for h in dict.fromkeys(h for _, h in steps):
        t = put(t, func_text(t, h), "")
    return t


def warnings(src, tag):
    o = OUT / ("obj_" + tag)
    if o.exists():
        shutil.rmtree(o)
    o.mkdir(parents=True)
    res = {}
    for tu in TUS:
        r = subprocess.run('cmd /s /c "' + PRE + f'cl {FLAGS} /Fo"{o}\\\\" "{src / tu}""', cwd=src, capture_output=True,
                           text=True, errors="replace")
        out = r.stdout + r.stderr
        if r.returncode:
            sys.exit(f"compile failed ({tag}): {tu}\n{out[-3000:]}")
        res[tu] = sorted(re.sub(r"\(\d+\)", "(L)", re.sub(r"^.*?\\src\\", "", l)).strip() for l in out.splitlines() if "warning" in l)
    return res


def base_tree():
    d = OUT / "base"
    if d.exists():
        shutil.rmtree(d)
    tar = subprocess.run(["git", "archive", REV, "mod/Nioh3CamKiProbe/src", "mod/shared"], cwd=REPO, check=True,
                         capture_output=True).stdout
    tarfile.open(fileobj=io.BytesIO(tar)).extractall(d)
    return d / "mod" / "Nioh3CamKiProbe" / "src"


def main():
    fails = 0
    srcs = {}
    for gi, (label, rel, name, steps) in enumerate(GROUPS):
        new = srcs.setdefault(rel, (REPO / rel).read_text(encoding="utf-8").replace("\r\n", "\n"))
        for h in dict.fromkeys(h for _, h in steps):
            ok = re.search(r"static\s+__forceinline\s+\w+\s+" + h + r"\(", new) is not None
            print(f"  {h}: {'static __forceinline' if ok else 'NOT static __forceinline'}")
            fails += not ok
    bases = []
    for gi, (label, rel, name, steps) in enumerate(GROUPS):
        old = base_text(REV, rel).replace("\r\n", "\n")
        b = tokens(func_text(old, name))
        bases.append(b)
        got = tokens(rebuild(srcs[rel], gi))
        if got == b:
            print(f"{label}: IDENTICAL ({len(got)} tokens) vs {REV}")
        else:
            i = next((k for k, (x, y) in enumerate(zip(b, got)) if x != y), min(len(b), len(got)))
            print(f"{label}: DIFFER at token {i} (base {len(b)}, rebuilt {len(got)})\n  base: {' '.join(b[max(0, i - 8):i + 8])}\n"
                  f"  new : {' '.join(got[max(0, i - 8):i + 8])}")
            fails += 1
    for rel in dict.fromkeys(g[1] for g in GROUPS):  # whole file: every split function of the file rebuilt at once
        t = srcs[rel]
        for gi in [i for i, g in enumerate(GROUPS) if g[1] == rel]:
            t = whole(t, gi)
        same = tokens(t) == tokens(base_text(REV, rel))
        print(f"{rel.rsplit('/', 1)[1]}: whole file (functions rebuilt, helpers removed) {'IDENTICAL' if same else 'DIFFER'} vs {REV}")
        fails += not same
    caught_n = 0
    for gi, where, old, new in TAMPERS:
        s = srcs[GROUPS[gi][1]]
        assert s.count(old) == 1, (where, old)
        assert old in func_text(s, where), (where, old)
        t = s.replace(old, new)
        try:
            caught = tokens(rebuild(t, gi)) != bases[gi]
        except (GlueError, ValueError):
            caught = True
        caught_n += caught
        print(f"  tamper {where}: {old[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
        fails += not caught
    print(f"tampers caught {caught_n}/{len(TAMPERS)}")
    wb, wn = warnings(base_tree(), "base"), warnings(CK / "src", "new")
    for tu in TUS:
        same = wb[tu] == wn[tu]
        print(f"warnings {tu}: base {len(wb[tu])}, split {len(wn[tu])}: {'EQUAL' if same else 'DIFFER'}")
        if not same:
            print("  base :", wb[tu], "\n  split:", wn[tu])
        fails += not same
    fails += binding_gate(REV, ("mod/Nioh3CamKiProbe/src",))  # argument binding (docs/dev/split-proof.md step 5)
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
