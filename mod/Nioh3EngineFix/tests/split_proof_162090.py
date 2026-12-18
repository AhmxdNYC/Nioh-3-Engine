r"""split_proof_162090.py - offline proof for the cx-pc #162090 EngineFix splits (no game), all in scenemirror.cpp:
EnsureInfra -> EiCopyObjects, EiTimestamps; CollectOps -> CoLearn, CoLen, CoNoteRange; OnSrv -> OsOwned, OsForget, OsRecord.

    py -I tests/split_proof_162090.py [base-rev, default 27d0d06b = rewrite/untangle with the claim rows, before this split]

The check puts every helper body back in place of its call: 'if (!EiCopyObjects(t)) return false;' -> its body without the
trailing 'return true;' (its early 'return false;' are EnsureInfra's own); 'if (!CoLearn(x, r)) continue;' -> its body without
'return true;', 'return false;' -> 'continue;'; 'T v = Helper(..);' -> its body without 'return v;'; 'if (c) Helper(..);' ->
'if (c) {body}'; a plain call -> its body. Every call's arguments must be the helper's parameter names, in order (so the moved
body reads the same variables). The rebuilt function's C token stream (comments and whitespace ignored) must be IDENTICAL to
the base revision's. Then every helper and each dispatcher gets one tamper (plus one argument tamper) and the rebuild must
DIFFER. Then scenemirror.cpp is compiled with build.bat's cl flags from base and split sources: warnings must be equal (line
numbers masked) and the split object must hold no call to a Co*/Os* helper (Fail calls are the control) (they are __forceinline on per-frame/per-SRV paths).
Ends "ALL SPLIT PROOFS OK". MSVC: env N3_MSVC_SETUP, else the repo's tools\msvc\setup_x64.bat.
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
REV = sys.argv[1] if len(sys.argv) > 1 else "27d0d06b"
REPO = EF.parents[1]
OUT = EF / "build" / "split162090"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["scenemirror.cpp"]
INLINE = ["CoLearn", "CoLen", "CoNoteRange", "OsOwned", "OsForget", "OsRecord"]
_setup = Path(os.environ["N3_MSVC_SETUP"]) if os.environ.get("N3_MSVC_SETUP") else REPO / "tools" / "msvc" / "setup_x64.bat"
PRE = ('call "%s" >nul && ' % _setup) if _setup.exists() else ""


def compile_tu(src, tag):
    """warning lines (line numbers masked) and dumpbin /disasm text of the TUs compiled from src"""
    o = OUT / ("obj_" + tag)
    o.mkdir(parents=True, exist_ok=True)
    res, syms = {}, {}
    for tu in TUS:
        r = subprocess.run('cmd /s /c "' + PRE + f'cl {FLAGS} /c /Fo"{o}\\\\" "{src / tu}""', cwd=src, capture_output=True,
                           text=True, errors="replace")
        out = r.stdout + r.stderr
        if r.returncode:
            sys.exit(f"compile failed ({tag}): {tu}\n{out[-3000:]}")
        res[tu] = sorted(re.sub(r"\(\d+\)", "(L)", re.sub(r"^.*?\\src\\", "", l)).strip() for l in out.splitlines() if "warning" in l)
        obj = o / (Path(tu).stem + ".obj")
        d = subprocess.run('cmd /s /c "' + PRE + f'dumpbin /nologo /disasm "{obj}""', capture_output=True, text=True, errors="replace")
        if d.returncode:
            sys.exit(f"dumpbin failed ({tag}): {d.stdout[-2000:]}")
        syms[tu] = d.stdout
    return res, syms


def base_tree():
    d = OUT / "base"
    if d.exists():
        shutil.rmtree(d)
    tar = subprocess.run(["git", "archive", REV, "mod/Nioh3EngineFix/src", "mod/shared"], cwd=REPO, check=True,
                         capture_output=True).stdout
    tarfile.open(fileobj=io.BytesIO(tar)).extractall(d)
    return d / "mod" / "Nioh3EngineFix" / "src"


def fn(text, sig):
    """function text from sig through its matching brace; braces in string/char literals and comments skipped"""
    a = text.index(sig)
    depth, j, n = 0, text.index("{", a), len(text)
    while j < n:
        c = text[j]
        if c in "\"'":
            j += 1
            while text[j] != c:
                j += 2 if text[j] == "\\" else 1
        elif text.startswith("//", j):
            j = text.index(chr(10), j)
            continue
        elif text.startswith("/*", j):
            j = text.index("*/", j) + 1
        elif c in "{}":
            depth += 1 if c == "{" else -1
            if depth == 0:
                return text[a:j + 1]
        j += 1
    raise ValueError(sig)


class GlueError(Exception):
    pass


def helper(s, name):
    """(param names, body) of helper 'name' (its definition, not a call)"""
    m = re.search(r"\b" + name + r"\(([^)]*)\)\s*\{", s)
    if not m:
        raise GlueError(name)
    params = [re.findall(r"\w+", p)[-1] for p in m.group(1).split(",") if p.strip()]
    f = fn(s, s[m.start():m.end()])
    return params, f[f.index("{") + 1:f.rindex("}")]


def bound(s, name, call):
    """body of helper name, after checking the call's argument list is exactly its parameter names"""
    params, b = helper(s, name)
    args = [a.strip() for a in re.search(name + r"\(([^)]*)\)", call).group(1).split(",") if a.strip()]
    if args != params:
        raise GlueError(f"{name}: args {args} != params {params}")
    return b


def put(text, old, new):
    if text.count(old) != 1:
        raise GlueError(old)
    return text.replace(old, new)


def strip_tail(b, ret, name):
    b = b.rstrip()
    if not b.endswith(ret) or b.count(ret) != 1:
        raise GlueError(name)
    return b[:-len(ret)]


REL = "mod/Nioh3EngineFix/src/scenemirror.cpp"
EI_SIG = "bool EnsureInfra(ID3D12Resource* anyRes) {"
CO_SIG = "bool CollectOps(const Buf* b, std::vector<Op>& ops, CurList& cur) {"
OS_SIG = "void OnSrv(ID3D12Device* dev,"


def ei_rebuild(s):
    d = fn(s, EI_SIG)
    c = "if (!EiCopyObjects(t)) return false;"
    d = put(d, c, strip_tail(bound(s, "EiCopyObjects", c), "return true;", "EiCopyObjects"))
    c = "EiTimestamps();"
    return put(d, c, bound(s, "EiTimestamps", c))


def co_rebuild(s):
    d = fn(s, CO_SIG)
    c = "if (!CoLearn(x, r)) continue;"
    d = put(d, c, strip_tail(bound(s, "CoLearn", c), "return true;", "CoLearn").replace("return false;", "continue;"))
    c = "uint64_t len = CoLen(s, x, lo);"
    d = put(d, c, strip_tail(bound(s, "CoLen", c), "return len;", "CoLen"))
    c = "CoNoteRange(x, lo, hi);"
    return put(d, c, bound(s, "CoNoteRange", c))


def os_rebuild(s):
    d = fn(s, OS_SIG)
    c = "bool owned = OsOwned(h);"
    d = put(d, c, strip_tail(bound(s, "OsOwned", c), "return owned;", "OsOwned"))
    c = "if (owned) OsForget(h);"
    d = put(d, c, "if (owned) {" + bound(s, "OsForget", c) + "}")
    c = "if (kind) OsRecord(res, desc, h, kind, use);"
    return put(d, c, "if (kind) {" + bound(s, "OsRecord", c) + "}")


GROUPS = [("EnsureInfra", EI_SIG, ei_rebuild), ("CollectOps", CO_SIG, co_rebuild), ("OnSrv", OS_SIG, os_rebuild)]

TAMPERS = [  # (group, function holding it, old, new)
    (0, "bool EiCopyObjects(", "CreateFence(0, D3D12_FENCE_FLAG_NONE", "CreateFence(1, D3D12_FENCE_FLAG_NONE"),
    (0, "void EiTimestamps(", "qd.Count = 2 * kAlloc;", "qd.Count = kAlloc;"),
    (0, EI_SIG, "    if (!EiCopyObjects(t)) return false;\n    EiTimestamps();", "    EiTimestamps();\n    if (!EiCopyObjects(t)) return false;"),
    (1, "__forceinline bool CoLearn(", "D3D12_RESOURCE_DIMENSION_BUFFER) return false;", "D3D12_RESOURCE_DIMENSION_BUFFER) return true;"),
    (1, "__forceinline uint64_t CoLen(", "len = std::min<uint64_t>(len, x.width - lo);", "len = std::min<uint64_t>(len, x.width);"),
    (1, "__forceinline void CoNoteRange(", "Range{lo, hi, false}", "Range{lo, hi, true}"),
    (1, CO_SIG, "uint64_t len = CoLen(s, x, lo);\n        CoNoteRange(x, lo, hi);", "CoNoteRange(x, lo, hi);\n        uint64_t len = CoLen(s, x, lo);"),
    (1, CO_SIG, "uint64_t len = CoLen(s, x, lo);", "uint64_t len = CoLen(s, x, hi);"),
    (2, "__forceinline bool OsOwned(", "g_owner.count(h.ptr) != 0;", "g_owner.count(h.ptr) == 0;"),
    (2, "__forceinline void OsForget(", "g_owner.erase(it);", "g_owner.erase(it->first);"),
    (2, "__forceinline void OsRecord(", "x.srv.size() < 4096", "x.srv.size() < 4095"),
    (2, OS_SIG, "    if (owned) OsForget(h);\n", "    OsForget(h);\n"),
]


def main():
    fails = 0
    old = base_text(REV, REL).replace("\r\n", "\n")
    new = (REPO / REL).read_text(encoding="utf-8").replace("\r\n", "\n")
    bases = []
    for label, sig, rb in GROUPS:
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
    for gi, where, o, n in TAMPERS:
        assert new.count(o) == 1, (where, o)
        assert o in fn(new, where), (where, o)
        t = new.replace(o, n)
        try:
            caught = tokens(GROUPS[gi][2](t)) != bases[gi]
        except GlueError:
            caught = True
        caught_n += caught
        print(f"  tamper {where.split('(')[0].split()[-1]}: {o[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
        fails += not caught
    print(f"tampers caught {caught_n}/{len(TAMPERS)}")
    (wb, _), (wn, sn) = compile_tu(base_tree(), "base"), compile_tu(EF / "src", "new")
    for tu in TUS:
        same = wb[tu] == wn[tu]
        print(f"warnings {tu}: base {len(wb[tu])}, split {len(wn[tu])}: {'EQUAL' if same else 'DIFFER'}")
        if not same:
            print("  base :", wb[tu], "\n  split:", wn[tu])
        fails += not same
        calls = {h: len(re.findall(r"\bcall\s+\?" + h + r"@", sn[tu])) for h in INLINE + ["Fail"]}
        out_of_line = [h for h in INLINE if calls[h]]
        print(f"call sites in {tu}: {calls} (Fail = control, must be > 0)")
        print(f"out-of-line __forceinline helpers in {tu}: {out_of_line or 'none'}")
        fails += bool(out_of_line) + (calls["Fail"] == 0)
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


# #163297 recut: split a31749bae (scenemirror EnsureInfra, CollectOps, OnSrv) changed /O2 code (split_codegen gate 10e4f20ca, a31749bae^..a31749bae CHANGED;
# its helpers were already __forceinline), so the split is undone on the tip. With EiCopyObjects gone this proof is the
# recut check: the tip == the tip with the split undone.
RECUT_SPLITS = ["a31749bae"]
RECUT_PATHS = ['mod/Nioh3EngineFix/src/scenemirror.cpp']


def recut():
    if "bool EiCopyObjects(" in (EF / "src" / "scenemirror.cpp").read_text(encoding="utf-8"):
        return None
    from split_recut import recut_gate, recut_rev  # noqa: E402
    rev = recut_rev(Path(__file__).name, RECUT_PATHS, REPO)
    print(f"#162090 split undone (recut #163297): recut check {rev[:9] if rev != '.' else 'working tree'}")
    return recut_gate("Nioh3EngineFix", RECUT_SPLITS, RECUT_PATHS, rev, REPO)


if __name__ == "__main__":
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    _rc = recut()
    if _rc is not None:
        sys.exit(_rc)
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), REV, ".", ["mod/Nioh3EngineFix/src"], cwd=_os.path.join(_t, "..", "..", ".."))
