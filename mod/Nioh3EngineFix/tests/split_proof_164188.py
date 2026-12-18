r"""split_proof_164188.py [FoGetBB + ListCallRT (#164359 pc2 gate #164424; ListCallTexCopy dropped: pc2 cl 14.44 CHANGED)] - offline proof for the cx-pc/0 #164188 EngineFix splits (next biggest unclaimed EF fns, no game):
fcap.h ListCall 50->44 (ListCallTexCopy: the CopyTextureRegion case block; ListCallRT: the OMSetRenderTargets case block),
frameoverlap.cpp FoGetBB 52->17 (FoGetBBPredicted: the g_lastWasFO predicted-index path, 'if (g_lastWasFO) { ... return idx; }'
-> 'if (g_lastWasFO) return FoGetBBPredicted(F1, a);').
Not split: ListCall's whole switch and its event-header fill each changed MSVC /O2 code (undone, not reshaped);
BuildNotFreedStub (frameoverlap.cpp) emits bytes through captured lambdas B/Q, so every helper would redeclare them and no
cut can rebuild token-identically: released (claims row).

    py -I mod/Nioh3EngineFix/tests/split_proof_164188.py [base-rev, default 980e4cff2 = rewrite/untangle before the FoGetBB+ListCallRT merge (#164424)]

Steps: (1) every helper is static __forceinline; (2) each call is replaced by its helper body with the call's arguments
bound to the parameters (split_bind.bind) plus the listed glue, and the rebuilt function's C tokens must be IDENTICAL to
the base function; (3) the whole file with the functions rebuilt and the helper definitions removed is token-IDENTICAL to
the base file; (4) one tamper per helper and one argument change per group must be CAUGHT; (5) gpuprof.cpp (includes
fcap.h) and frameoverlap.cpp compile with build.bat's cl flags to equal warning lists (line numbers masked);
(6) split_bind.gated_exit: argument binding + the MSVC /O2 codegen gate (split_codegen). Ends "ALL SPLIT PROOFS OK".
MSVC: env N3_MSVC_SETUP, else the repo's tools\msvc\setup_x64.bat.
"""
import io
import os
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

EF = Path(__file__).resolve().parents[1]
REPO = EF.parents[1]
sys.path.insert(0, str(REPO / "mod" / "shared"))
import split_bind as sb  # noqa: E402

BASE = sys.argv[1] if len(sys.argv) > 1 else "980e4cff2"
OUT = EF / "build" / "split164188"
FLAGS = "/nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["frameoverlap.cpp", "gpuprof.cpp"]
_setup = Path(os.environ["N3_MSVC_SETUP"]) if os.environ.get("N3_MSVC_SETUP") else REPO / "tools" / "msvc" / "setup_x64.bat"
PRE = ('call "%s" >nul && ' % _setup) if _setup.exists() else ""


class GlueError(Exception):
    pass


def fn(text, sig):
    """function text from its signature through the matching closing brace"""
    if text.count(sig) != 1:
        raise GlueError(sig)
    a = text.index(sig)
    i, depth = text.index("{", a + len(sig) - 1), 0
    for j in range(i, len(text)):
        depth += {"{": 1, "}": -1}.get(text[j], 0)
        if depth == 0:
            return text[a:j + 1]
    raise GlueError(sig)


def seq_find(t, pat, start=0):
    for i in range(start, len(t) - len(pat) + 1):
        if t[i:i + len(pat)] == pat:
            return i
    return -1


def calls(t, name):
    """[(start, end)] token spans of every `name ( ... )` call in t"""
    out, i = [], 0
    while True:
        i = seq_find(t, [name, "("], i)
        if i < 0:
            return out
        out.append((i, sb._close(t, i + 1) + 1))
        i += 1


def bound(src, hsig, call_toks):
    """helper body tokens with the parameters bound to the call's arguments"""
    return sb.tokens(sb.bind(fn(src, hsig), " ".join(call_toks)))  # real tokens: string literals keep their spaces


def expand(src, t, h, inner=()):
    """replace every call statement of helper h in token list t by its bound body + glue (h: name, sig, kind); helper
    calls inside that body (inner helpers) are expanded first"""
    name, hsig, kind = h
    while True:
        cs = calls(t, name)
        if not cs:
            return t
        a, b = cs[0]
        body = bound(src, hsig, t[a:b])
        for ih in inner:
            body = expand(src, body, ih)
        if kind == "stmt":  # `H(args);` <- body
            if t[b] != ";":
                raise GlueError(name)
            t = t[:a] + body + t[b + 1:]
        elif kind == "retblock":  # `return H(args);` <- `{ body }` (body ends with its own return)
            if t[a - 1] != "return" or t[b] != ";" or body[-3:-1] != ["return", "idx"]:
                raise GlueError(name)
            t = t[:a - 1] + ["{"] + body + ["}"] + t[b + 1:]
        else:
            raise GlueError(kind)


SRC = "mod/Nioh3EngineFix/src/"
LC_SIG = "void ListCall(void* list, int set, int slot, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t* regs) {"
TEX = ("ListCallTexCopy", "static __forceinline void ListCallTexCopy(", "stmt")
RT = ("ListCallRT", "static __forceinline void ListCallRT(", "stmt")
BB_SIG = "UINT __fastcall FoGetBB(void* sc) {"
PRED = ("FoGetBBPredicted", "static __forceinline UINT FoGetBBPredicted(", "retblock")
# (label, file, function sig, helpers in expansion order (outer first), helper definition sigs to remove)
GROUPS = [("frameoverlap.cpp FoGetBB", SRC + "frameoverlap.cpp", BB_SIG, [PRED], [PRED]),
          ("fcap.h ListCall", SRC + "fcap.h", LC_SIG, [RT], [RT])]


def rebuild(src, sig, helpers):
    """the split function's tokens with every helper call replaced by its bound body (+ glue)"""
    t = sb.tokens(fn(src, sig))
    for h in helpers:
        t = expand(src, t, h, [x for x in helpers if x is not h])
    return t


def base_text(rev, rel):
    return subprocess.run(["git", "show", f"{rev}:{rel}"], cwd=REPO, check=True, capture_output=True).stdout.decode("utf-8")


def whole(src, gi):
    """the split file with the function rebuilt and every helper definition removed, as tokens"""
    label, rel, sig, helpers, defs = GROUPS[gi]
    t = src.replace(fn(src, sig), " ".join(rebuild(src, sig, helpers)), 1)
    for _, hsig, _ in defs:
        t = t.replace(fn(t, hsig), "", 1)
    return sb.tokens(t)


def check_fn(src, gi):
    label, rel, sig, helpers, defs = GROUPS[gi]
    return rebuild(src, sig, helpers)


TAMPERS = [  # (group, function holding it, old, new): one per helper + one call-site argument change per group
    (0, "static __forceinline UINT FoGetBBPredicted(", "F1 - (a >> 8) <= 3", "F1 - (a >> 8) <= 2"),
    (0, "static __forceinline UINT FoGetBBPredicted(", "r.predValid = 1;", "r.predValid = 0;"),
    (0, BB_SIG, "return FoGetBBPredicted(F1, a);", "return FoGetBBPredicted(a, F1);"),
    (1, "static __forceinline void ListCallRT(", "(a3 & 0xFF) ? h[0].ptr : h[i].ptr", "(a3 & 0xFF) ? h[i].ptr : h[0].ptr"),
    (1, LC_SIG, "ListCallRT(e, a1, a2, a3, regs);", "ListCallRT(e, a2, a1, a3, regs);"),
]


def warnings(src, tag):
    """warning lines of TUS compiled from src (a mod/Nioh3EngineFix/src dir) with build.bat's cl flags; line numbers masked"""
    o = OUT / ("obj_" + tag)
    o.mkdir(parents=True, exist_ok=True)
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
    tops = [t for t in subprocess.run(["git", "ls-tree", "--name-only", BASE], cwd=REPO, check=True, capture_output=True,
                                      text=True).stdout.split() if t == "mod" or t.endswith(".h")]
    tar = subprocess.run(["git", "archive", BASE, *tops], cwd=REPO, check=True, capture_output=True).stdout
    tarfile.open(fileobj=io.BytesIO(tar)).extractall(d, filter="data")
    return d / "mod" / "Nioh3EngineFix" / "src"


def main():
    fails = 0
    for label, rel, sig, helpers, defs in GROUPS:
        s = (REPO / rel).read_text(encoding="utf-8")
        for _, hsig, _ in defs:
            ok = s.count(hsig) == 1
            print(f"  {hsig.split('(')[0].split()[-1]}: {'static __forceinline' if ok else 'NOT static __forceinline'}")
            fails += not ok
    srcs, bases = [], []
    for gi, (label, rel, sig, helpers, defs) in enumerate(GROUPS):
        old = base_text(BASE, rel).replace("\r\n", "\n")
        new = (REPO / rel).read_text(encoding="utf-8").replace("\r\n", "\n")
        srcs.append(new)
        b = sb.tokens(fn(old, sig))
        bases.append(b)
        try:
            got = check_fn(new, gi)
        except GlueError as e:
            got = [f"GLUE ERROR {e}"]
        if got == b:
            print(f"{label}: IDENTICAL ({len(got)} tokens) vs {BASE}")
        else:
            i = next((k for k, (x, y) in enumerate(zip(b, got)) if x != y), min(len(b), len(got)))
            print(f"{label}: DIFFER at token {i} (base {len(b)}, rebuilt {len(got)})\n  base: {' '.join(b[max(0, i - 8):i + 8])}\n"
                  f"  new : {' '.join(got[max(0, i - 8):i + 8])}")
            fails += 1
        same = whole(new, gi) == sb.tokens(old)
        print(f"{label}: whole file (function rebuilt, helpers removed) {'IDENTICAL' if same else 'DIFFER'} vs {BASE}")
        fails += not same
    caught_n = 0
    for gi, where, old, new in TAMPERS:
        s = srcs[gi]
        assert s.count(old) == 1, (where, old)
        assert old in fn(s, where), (where, old)
        t = s.replace(old, new)
        try:
            caught = check_fn(t, gi) != bases[gi]
        except (GlueError, ValueError):
            caught = True
        caught_n += caught
        print(f"  tamper {where.split('(')[0].split()[-1]}: {old.strip()[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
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


if __name__ == "__main__":
    sb.gated_exit(main(), BASE, ".", ["mod/Nioh3EngineFix/src"], cwd=str(REPO))
