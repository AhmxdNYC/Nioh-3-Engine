r"""split_proof_162010.py - offline proof for the cx-pc2 #162010 EngineFix split (no game): the #161903 CbuTableCall split
redone with every helper __forceinline (cx-ops #162006 held it: CbuScan was called out of line in the hot path):
cbvupload.cpp CbuTableCall -> CbuUntrack, CbuScan, CbuBindCached, CbuCutRedo, CbuStore, CbuNoteTable.

    py -I tests/split_proof_162010.py [base-rev, default 6dd60e886 = rewrite/untangle with cbvupload.cpp before this split]

Also checks every helper is declared __forceinline (the call check is tests/split_disasm_162010.py).

The check puts every helper body back in place of its call (each is a plain call -> its body).
The rebuilt function's C token stream (comments and whitespace ignored) must be IDENTICAL to the base revision's. Then every
helper and each dispatcher gets one tamper and the same rebuild must DIFFER, so the check is real. Last, cbvupload.cpp
is compiled with build.bat's cl flags from base and split sources: warnings must be equal
(line numbers masked). Ends "ALL SPLIT PROOFS OK". MSVC: env N3_MSVC_SETUP, else the repo's tools\msvc\setup_x64.bat, else
the pmsvc one.
"""
import io
import os
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "Nioh3Training" / "tests"))
from split_proof_lib import base_text, tokens  # noqa: E402

EF = Path(__file__).resolve().parents[1]
REV = sys.argv[1] if len(sys.argv) > 1 else "6dd60e886"
REPO = EF.parents[1]
OUT = EF / "build" / "split162010"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["cbvupload.cpp"]
_setup = Path(os.environ["N3_MSVC_SETUP"]) if os.environ.get("N3_MSVC_SETUP") else REPO / "tools" / "msvc" / "setup_x64.bat"
if not _setup.exists():
    _setup = Path(r"C:\Users\User\pmsvc\msvc\setup_x64.bat")
PRE = ('call "%s" >nul && ' % _setup) if _setup.exists() else ""


def warnings(src, tag):
    """warning lines of the TUs compiled from src (a mod/Nioh3EngineFix/src dir); line numbers masked"""
    o = OUT / ("obj_" + tag)
    o.mkdir(parents=True, exist_ok=True)
    res = {}
    for tu in TUS:
        r = subprocess.run('cmd /s /c "' + PRE + f'cl {FLAGS} /c /Fo"{o}\\\\" "{src / tu}""', cwd=src, capture_output=True,
                           text=True, errors="replace")
        out = r.stdout + r.stderr
        if r.returncode:
            sys.exit(f"compile failed ({tag}): {tu}\n{out[-3000:]}")
        res[tu] = sorted(re.sub(r"\(\d+\)", "(L)", re.sub(r"^.*?\\src\\", "", l)).strip() for l in out.splitlines() if "warning" in l)
    return res


def base_tree():
    """REV's EF src + the shared headers the TUs reach under build/split162010/base"""
    d = OUT / "base"
    if d.exists():
        shutil.rmtree(d)
    tar = subprocess.run(["git", "archive", REV, "mod/Nioh3EngineFix/src", "mod/shared", "mod/settings", "mod/menu_navigation.h",
                          "mod/rematch_menu_bridge.h", "mod/Nioh3Training/src"], cwd=REPO, check=True, capture_output=True).stdout
    tarfile.open(fileobj=io.BytesIO(tar)).extractall(d)
    return d / "mod" / "Nioh3EngineFix" / "src"


def fn(text, sig):
    """Text of the function whose definition starts with sig (signature through matching closing brace)."""
    a = text.index(sig)
    i, depth = text.index("{", a), 0
    for j in range(i, len(text)):
        depth += {"{": 1, "}": -1}.get(text[j], 0)
        if depth == 0:
            return text[a:j + 1]
    raise ValueError(sig)


def body(text, sig):
    f = fn(text, sig)
    return f[f.index("{") + 1:f.rindex("}")]


class GlueError(Exception):
    pass


def put(text, old, new):
    if text.count(old) != 1:
        raise GlueError(old)
    return text.replace(old, new)


def bool_body(s, sig):
    """a 'false = stop' helper as the original inline code: drop the trailing 'return true;', 'return false;' -> 'return;'"""
    b = body(s, sig).rstrip()
    if not b.endswith("return true;") or b.count("return false;") != 1:
        raise GlueError(sig)
    return b[:-len("return true;")].replace("return false;", "return;")


def ret_body(s, sig, ok, bad, repl):
    """a helper whose trailing 'ok' return and early 'bad' returns map back to the inline code: drop the trailing ok, bad -> repl"""
    b = body(s, sig).rstrip()
    if not b.endswith(ok) or bad not in b:
        raise GlueError(sig)
    b = b[:-len(ok)]
    if ok in b:
        raise GlueError(sig)
    return b.replace(bad, repl)


def blk(s, sig):
    return "{" + body(s, sig) + "}"


def cont_body(s, sig, ok, bad, repl):
    """helper body mapped back to inline loop code: drop the trailing ok return (if any), bad -> repl"""
    b = body(s, sig).rstrip()
    if ok:
        if not b.endswith(ok):
            raise GlueError(sig)
        b = b[:-len(ok)]
        if ok in b:
            raise GlueError(sig)
    if bad not in b:
        raise GlueError(sig)
    return b.replace(bad, repl)


def rebuild_with(steps):
    def rb(s, sig):
        d = fn(s, sig)
        for call, hsig, kind in steps:
            if kind == "body":
                d = put(d, call, body(s, hsig))
            elif kind == "cont":
                d = put(d, call, cont_body(s, hsig, "return false;", "return true;", "continue;"))
            else:  # "loop": a loop body whose 'continue;' became 'return;'
                d = put(d, call, cont_body(s, hsig, None, "return;", "continue;"))
        return d
    return rb


CBU_REL = "mod/Nioh3EngineFix/src/cbvupload.cpp"
CBU_SIG = 'extern "C" void CbuTableCall(uint8_t* c, int* rootIdx, int stage, uint8_t* layout, uint64_t* fenceCache) {'
CBU = [("CbuUntrack(c);", "void CbuUntrack(", "body"),
       ("CbuScan(x, k, c, stage, ent, count, mask0, tag, list, stag, cbn, mask, maskWould);", "void CbuScan(", "body"),
       ("CbuBindCached(c, k, stage, list, root, t, n, maskp, mask);", "void CbuBindCached(", "body"),
       ("CbuCutRedo(x, k, t, c, rootIdx, stage, layout, fenceCache, mask0, mask, maskp);", "void CbuCutRedo(", "body"),
       ("CbuStore(x, c, stage, ent, count, mask, tag, list, stag);", "void CbuStore(", "body"),
       ("CbuNoteTable(x, t, c, ring, cur0, wraps0, n, tag, list, stag, root);", "void CbuNoteTable(", "body")]

GROUPS = [("cbvupload.cpp CbuTableCall", CBU_REL, CBU_SIG, lambda s: rebuild_with(CBU)(s, CBU_SIG))]

TAMPERS = [  # (group index, function holding it, old, new) on the split source; one per helper + one for the dispatcher
    (0, "void CbuUntrack(", "if (z->c == c) z->tracking = false;", "if (z->c != c) z->tracking = false;"),
    (0, "void CbuScan(", "++k.noopSame;", "++k.noopAny;"),
    (0, "void CbuBindCached(", "[0x100 / 8]", "[0x108 / 8]"),
    (0, "void CbuCutRedo(", "++k.cutRedo;", "++k.cuts;"),
    (0, "void CbuStore(", "r.stag = stag;", "r.stag = tag;"),
    (0, "void CbuNoteTable(", "t.root = root;", "t.root = 0;"),
    (0, CBU_SIG, "CbuStore(x, c, stage, ent, count, mask, tag, list, stag);\n    CbuNoteTable(",
     "CbuStore(x, c, stage, ent, count, mask0, tag, list, stag);\n    CbuNoteTable("),
]


def main():
    fails = 0
    cbu = (REPO / CBU_REL).read_text(encoding="utf-8")
    for _, hsig, _ in CBU:
        ok = ("__forceinline " + hsig) in cbu
        print(f"  {hsig[5:-1]}: {'__forceinline' if ok else 'NOT __forceinline'}")
        fails += not ok
    srcs, bases = [], []
    for label, rel, sig, rb in GROUPS:
        old = base_text(REV, rel).replace("\r\n", "\n")
        new = (REPO / rel).read_text(encoding="utf-8").replace("\r\n", "\n")
        srcs.append(new)
        b = tokens(fn(old, sig))
        bases.append(b)
        got = tokens(rb(new))
        if got == b:
            print(f"{label}: IDENTICAL ({len(got)} tokens) vs {REV}")
        else:
            i = next((k for k, (x, y) in enumerate(zip(b, got)) if x != y), min(len(b), len(got)))
            print(f"{label}: DIFFER at token {i} (base {len(b)}, rebuilt {len(got)})\n  base: {' '.join(b[max(0, i - 8):i + 8])}\n"
                  f"  new : {' '.join(got[max(0, i - 8):i + 8])}")
            fails += 1
    caught_n = 0
    for gi, where, old, new in TAMPERS:
        s = srcs[gi]
        assert s.count(old) == 1, (where, old)
        assert old in fn(s, where), (where, old)
        t = s.replace(old, new)
        try:
            caught = tokens(GROUPS[gi][3](t)) != bases[gi]
        except GlueError:
            caught = True
        caught_n += caught
        print(f"  tamper {where.split('(')[0]}: {old[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
        fails += not caught
    print(f"tampers caught {caught_n}/{len(TAMPERS)}")
    wb, wn = warnings(base_tree(), "base"), warnings(EF / "src", "new")
    for tu in TUS:
        same = wb[tu] == wn[tu]
        print(f"warnings {tu}: base {len(wb[tu])}, split {len(wn[tu])}: {'EQUAL' if same else 'DIFFER'}")
        if not same:
            print("  base :", wb[tu], "\n  split:", wn[tu])
        fails += not same
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


# #163151 recut: split 9503a1981 changed /O2 code; once recut this proof is the recut check.
RECUT_SPLITS = ["9503a1981"]
RECUT_PATHS = ['mod/Nioh3EngineFix/src/cbvupload.cpp']


if __name__ == "__main__":
    _osr = __import__("os").path  # (#163151 recut)
    sys.path.insert(0, _osr.join(_osr.dirname(_osr.abspath(__file__)), "..", "..", "shared"))
    from split_recut import proof_recut  # noqa: E402
    _rc = proof_recut(__file__, "Nioh3EngineFix", RECUT_SPLITS, RECUT_PATHS)
    if _rc is not None:
        sys.exit(_rc)
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), REV, ".", ["mod/Nioh3EngineFix/src"], cwd=_os.path.join(_t, "..", "..", ".."))
